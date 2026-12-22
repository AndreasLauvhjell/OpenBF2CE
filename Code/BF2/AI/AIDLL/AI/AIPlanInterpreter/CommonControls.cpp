// Shared vehicle steering helpers for CarControl and TankControl (libaidll.so CommonControls TU).
// static init: the <iostream> guard object only (ELF 0x2B0910, __tcf_0 0x2B0970, _GLOBAL__I 0x2B09A0).
// Bodies recovered from the libaidll.so ELF; addresses identify each body below.
// Comparisons are written as compiled, so NaN takes the branch the x87/SSE code takes.
// The dedicated obstacle-space projection preserves the ELF's live offsets and selective
// dot-product stores. The other control helpers have separate arithmetic comparisons.

#include "CommonControls.h"
#include "../../../../Platform/X87Compat.h"
#include "../AIUtils/ObstacleSpaceArithmetic.h"
#include "../AIUtils/TickArithmetic.h"

#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBot/CommunicationAgent.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIUtils/OpenBF2AiRunOver.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../../Math/LocalBoundingBox.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Math/Vec3.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <iostream>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {

namespace {

inline Information* lookupInformation(unsigned int handle)
{
    return informationManager->getInformation(handle);
}

// [CHOSEN, not recovered] Personal mod: the hull's half width and half length (LocalBoundingBox size
// halved), measured from the object's position.
void hullHalfExtents(IPIPhysical* physical, float& halfWidth, float& halfLength)
{
    LocalBoundingBox* const box = const_cast<LocalBoundingBox*>(physical->getLocalBoundingBox());
    const Vec3& size = box->getSize();
    halfWidth = size.x * 0.5f;
    halfLength = size.z * 0.5f;
}

// [CHOSEN, not recovered] Personal mod: the limit for a soldier `gap` metres beside the hull:
// sqrt(2 * decel * gap), 0 when touching.
inline float sideLimit(float gap, float decel)
{
    return (gap > 0.0f) ? std::sqrt(2.0f * decel * gap) : 0.0f;
}

// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.vehicleSoldierBrake. The speed limit for the
// friendly (same side, alive) soldiers in the vehicle's path. The path runs along the facing, reversed
// while the vehicle moves backwards (with vehicleSoldierBrakeSides also while the move status is a
// reverse status, above 7). A soldier counts within the corridor (vehicleSoldierBrakeBoxWidth 1: the
// hull's half width + his radius + 0.5 m; 0: both smallest radii) and within vehicleSoldierBrakeRange
// of gap (0: the stopping distance v^2 / (2 * decel) + stopDist + 2 m). The gap is the distance to the
// front of the hull (BoxWidth 1) or the centre distance minus both smallest radii (BoxWidth 0), and the
// limit is sqrt(2 * decel * (gap - stopDist)), 0 inside stopDist. vehicleSoldierBrakeClosing adds the
// soldier's speed along our path when he moves away from us. With vehicleSoldierBrakeSides and below
// 3 m/s, soldiers beside the hull (in the corridor, not ahead of the front) are limited by their side
// gap, sqrt(2 * decel * gap). `nearest` receives the counted soldier with the smallest gap (the horn
// target) and `nearestGap` that gap. Returns 9999 when no soldier counts.
float friendlySoldierSpeedLimit(Bot* bot, Information* info, const Vec3& velocity, float speed,
                                const Vec3& position, Information*& nearest, float& nearestGap)
{
    nearest = 0;
    nearestGap = 99999.0f;
    const int side = bot->getSide();
    const float stopDist = openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierStopDist, side, 4.0f);
    float decel = openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierBrakeDecel, side, 4.0f);
    if (!(decel > 0.1f))
        decel = 0.1f;
    const float rangeSwitch = openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierBrakeRange, side, 30.0f);
    const bool boxWidth =
        openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierBrakeBoxWidth, side, 0.0f) > 0.0f;
    const bool closing =
        openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierBrakeClosing, side, 0.0f) > 0.0f;
    const bool sides = openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierBrakeSides, side, 0.0f) > 0.0f;
    const float absSpeed = std::fabs(speed);
    const float range = (rangeSwitch > 0.0f) ? rangeSwitch : absSpeed * absSpeed / (2.0f * decel) + stopDist + 2.0f;
    const bool sideCheck = sides && 3.0f > absSpeed;
    const Vec3 facing = info->getFaceing();
    const float facingDot = facing.x * velocity.x + facing.y * velocity.y + facing.z * velocity.z;
    float sign = (0.0f > facingDot) ? -1.0f : 1.0f;
    if (sides && static_cast<BotMain*>(bot)->getMoveToStatus() > 7)
        sign = -1.0f;
    Vec3 heading;
    heading.x = facing.x * sign;
    heading.y = facing.y * sign;
    heading.z = facing.z * sign;
    IPIPhysical* const ownPhysical = info->getPhysical();
    if (!ownPhysical)
        return 9999.0f;
    const float ownRadius = ownPhysical->getSmallestRadius();
    float halfWidth = 0.0f;
    float halfLength = 0.0f;
    if (boxWidth || sides)
        hullHalfExtents(ownPhysical, halfWidth, halfLength);
    float lowest = 9999.0f;
    const std::vector<unsigned int>& obstacles = bot->getBotNavigation()->getObstacles();
    for (unsigned int i = 0; i < obstacles.size(); ++i)
    {
        Information* const other = lookupInformation(obstacles[i]);
        if (other == 0 || other == info || !other->isOfType(ITSoldier) || other->getSide() != info->getSide())
            continue;
        IPIPhysical* const otherPhysical = other->getPhysical();
        if (otherPhysical == 0 || !(otherPhysical->getHealth() > 0.0f))
            continue;
        const Vec3& otherPosition = other->getPosition();
        Vec3 offset;
        offset.x = otherPosition.x - position.x;
        offset.y = otherPosition.y - position.y;
        offset.z = otherPosition.z - position.z;
        const float along = heading.x * offset.x + heading.y * offset.y + heading.z * offset.z;
        const float soldierRadius = otherPhysical->getSmallestRadius();
        Vec3 perpendicular;
        perpendicular.x = offset.x - heading.x * along;
        perpendicular.y = offset.y - heading.y * along;
        perpendicular.z = offset.z - heading.z * along;
        const float perpendicularSq =
            perpendicular.x * perpendicular.x + perpendicular.y * perpendicular.y + perpendicular.z * perpendicular.z;
        float gap;
        float limit;
        if (boxWidth)
        {
            const float corridor = halfWidth + soldierRadius + 0.5f;
            if (perpendicularSq > corridor * corridor)
                continue;
            if (along > halfLength)
            {
                gap = along - halfLength - soldierRadius;
                if (gap > range)
                    continue;
                limit = (gap > stopDist) ? std::sqrt(2.0f * decel * (gap - stopDist)) : 0.0f;
            }
            else if (sideCheck && along > -halfLength)
            {
                gap = std::sqrt(perpendicularSq) - halfWidth - soldierRadius;
                limit = sideLimit(gap, decel);
            }
            else
            {
                continue;
            }
        }
        else
        {
            const float radii = ownRadius + soldierRadius;
            if (along > 0.0f && !(perpendicularSq > radii * radii))
            {
                gap = std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z) - radii;
                if (gap > range)
                    continue;
                limit = (gap > stopDist) ? std::sqrt(2.0f * decel * (gap - stopDist)) : 0.0f;
            }
            else if (sideCheck && !(along > 0.0f) && along > -halfLength)
            {
                const float corridor = halfWidth + soldierRadius + 0.5f;
                if (perpendicularSq > corridor * corridor)
                    continue;
                gap = std::sqrt(perpendicularSq) - halfWidth - soldierRadius;
                limit = sideLimit(gap, decel);
            }
            else
            {
                continue;
            }
        }
        if (closing)
        {
            if (IPIMobile* const otherMobile = other->getMobile())
            {
                const Vec3& otherSpeed = otherMobile->getSpeed();
                const float away = heading.x * otherSpeed.x + heading.y * otherSpeed.y + heading.z * otherSpeed.z;
                if (away > 0.0f)
                    limit += away;
            }
        }
        if (lowest > limit)
            lowest = limit;
        if (nearestGap > gap)
        {
            nearestGap = gap;
            nearest = other;
        }
    }
    return lowest;
}

// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.vehicleSoldierSteer. Whether checkCollisions
// takes `other` as an obstacle: vanilla skips every soldier; with the switch a friendly, alive soldier
// is kept.
bool steerAroundSoldier(Bot* bot, Information* info, Information* other)
{
    if (!(openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierSteer, bot->getSide(), 0.0f) > 0.0f))
        return false;
    if (other->getSide() != info->getSide())
        return false;
    IPIPhysical* const otherPhysical = other->getPhysical();
    return otherPhysical && otherPhysical->getHealth() > 0.0f;
}

// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.vehicleSoldierSweep. Whether a friendly,
// alive soldier will be inside the hull box (grown by his radius) at `sweep` / 2 or `sweep` seconds,
// with the vehicle moved by its velocity and turned by `yawRate` (rad/s, positive = facing turns from
// +X towards +Z) and the soldier moved by his own velocity. Returns the first such soldier, or null.
Information* sweepSoldier(Bot* bot, Information* info, float sweep, float yawRate)
{
    IPIPhysical* const ownPhysical = info->getPhysical();
    IPIMobile* const ownMobile = info->getMobile();
    if (!ownPhysical || !ownMobile)
        return 0;
    float halfWidth;
    float halfLength;
    hullHalfExtents(ownPhysical, halfWidth, halfLength);
    const Vec3 facing = info->getFaceing();
    const float facingLength = std::sqrt(facing.x * facing.x + facing.z * facing.z);
    if (!(facingLength > 1e-05f))
        return 0;
    const float fx0 = facing.x / facingLength;
    const float fz0 = facing.z / facingLength;
    const Vec3& position = info->getPosition();
    const Vec3& velocity = ownMobile->getSpeed();
    const std::vector<unsigned int>& obstacles = bot->getBotNavigation()->getObstacles();
    for (unsigned int i = 0; i < obstacles.size(); ++i)
    {
        Information* const other = lookupInformation(obstacles[i]);
        if (other == 0 || other == info || !other->isOfType(ITSoldier) || other->getSide() != info->getSide())
            continue;
        IPIPhysical* const otherPhysical = other->getPhysical();
        if (otherPhysical == 0 || !(otherPhysical->getHealth() > 0.0f))
            continue;
        const float soldierRadius = otherPhysical->getSmallestRadius();
        const Vec3& otherPosition = other->getPosition();
        Vec3 otherVelocity;
        otherVelocity.x = otherVelocity.y = otherVelocity.z = 0.0f;
        if (IPIMobile* const otherMobile = other->getMobile())
            otherVelocity = otherMobile->getSpeed();
        for (int step = 1; step <= 2; ++step)
        {
            const float t = sweep * 0.5f * static_cast<float>(step);
            const float angle = yawRate * t;
            const float c = std::cos(angle);
            const float sn = std::sin(angle);
            const float fx = fx0 * c - fz0 * sn;
            const float fz = fx0 * sn + fz0 * c;
            const float dx = (otherPosition.x + otherVelocity.x * t) - (position.x + velocity.x * t);
            const float dz = (otherPosition.z + otherVelocity.z * t) - (position.z + velocity.z * t);
            const float along = fx * dx + fz * dz;
            const float lateral = fz * dx - fx * dz;
            if (halfLength + soldierRadius > std::fabs(along) && halfWidth + soldierRadius > std::fabs(lateral))
                return other;
        }
    }
    return 0;
}

// [CHOSEN, not recovered] Personal mod: the ev=contact line (runOverLog 1). A friendly, alive soldier
// within 0.5 m of the hull box of a bot-driven vehicle moving faster than 2 m/s: the vehicle, its
// speed, where the soldier is (front, side, rear), whether the soldier brake holds the vehicle and
// its limit, the soldier's pose, the move status (above 7 = reverse), whether the vehicle steers
// around a soldier (its collided object is a soldier: 1 this one, 2 another), whether the vehicle is
// the victim bot's enter or repair target, and the victim's speed. At most one line per bot and
// soldier per 5 s.
void contactCheck(Bot* bot, Information* info, float speed, float soldierLimit, double now,
                  openbf2runover::EventState* state, openbf2runover::TemplateStats* vehicleStats)
{
    IPIPhysical* const ownPhysical = info->getPhysical();
    if (!ownPhysical || !state)
        return;
    float halfWidth;
    float halfLength;
    hullHalfExtents(ownPhysical, halfWidth, halfLength);
    const Vec3 facing = info->getFaceing();
    float fx = facing.x;
    float fz = facing.z;
    const float facingLength = std::sqrt(fx * fx + fz * fz);
    if (!(facingLength > 1e-05f))
        return;
    fx /= facingLength;
    fz /= facingLength;
    const Vec3& position = info->getPosition();
    const int side = bot->getSide();
    const unsigned int ownPrimary = info->isPrimary() ? bot->getCurrentEquipment() : info->getPrimaryObject(side);
    const unsigned int collided = static_cast<BotMain*>(bot)->getCollidedObject();
    const std::vector<unsigned int>& obstacles = bot->getBotNavigation()->getObstacles();
    for (unsigned int i = 0; i < obstacles.size(); ++i)
    {
        Information* const other = lookupInformation(obstacles[i]);
        if (other == 0 || other == info || !other->isOfType(ITSoldier) || other->getSide() != info->getSide())
            continue;
        IPIPhysical* const otherPhysical = other->getPhysical();
        if (otherPhysical == 0 || !(otherPhysical->getHealth() > 0.0f))
            continue;
        const Vec3& otherPosition = other->getPosition();
        const float dx = otherPosition.x - position.x;
        const float dz = otherPosition.z - position.z;
        const float along = fx * dx + fz * dz;
        const float lateral = fz * dx - fx * dz;
        float outAlong = std::fabs(along) - halfLength;
        float outLateral = std::fabs(lateral) - halfWidth;
        if (0.0f > outAlong)
            outAlong = 0.0f;
        if (0.0f > outLateral)
            outLateral = 0.0f;
        const float gap = std::sqrt(outAlong * outAlong + outLateral * outLateral) - otherPhysical->getSmallestRadius();
        if (!(0.5f > gap))
            continue;
        if (state->lastContact == obstacles[i] && now - state->lastContactTime < 5.0)
            continue;
        state->lastContact = obstacles[i];
        state->lastContactTime = now;
        ++openbf2runover::stats().contacts[openbf2runover::sideIndex(side)];
        if (vehicleStats)
            ++vehicleStats->contacts;
        if (openbf2runover::Leg* const leg = openbf2runover::leg(bot->getBotId()))
            ++leg->contacts;
        int steering = 0;
        if (collided != 0xFFFFFFFFu)
        {
            if (collided == obstacles[i])
                steering = 1;
            else if (Information* const collidedInfo = lookupInformation(collided))
                steering = collidedInfo->isOfType(ITSoldier) ? 2 : 0;
        }
        int victimTarget = 0;
        if (Bot* const victimBot = IBotManager::instance->getBotFromPlayerId(other->getPlayerId()))
        {
            const unsigned int targets[3] = { victimBot->getChangeTarget(), victimBot->getRepairTarget(),
                                              victimBot->getWantedRepairTarget() };
            for (unsigned int k = 0; k < 3 && !victimTarget; ++k)
            {
                Information* const targetInfo = lookupInformation(targets[k]);
                if (!targetInfo)
                    continue;
                const unsigned int targetPrimary = targetInfo->isPrimary() ? targets[k] : targetInfo->getPrimaryObject(side);
                if (targetPrimary == ownPrimary)
                    victimTarget = static_cast<int>(k) + 1;   // 1 enter, 2 repair, 3 wanted repair
            }
        }
        float victimSpeed = 0.0f;
        if (IPIMobile* const otherMobile = other->getMobile())
            victimSpeed = otherMobile->getSpeedMagnitude();
        const char* where = "side";   // front / rear: the leading / trailing end of the travel
        if (outAlong > 0.0f && along > 0.0f)
            where = (speed < 0.0f) ? "rear" : "front";
        else if (outAlong > 0.0f)
            where = (speed < 0.0f) ? "front" : "rear";
        int pose = 0;
        if (other->getAIObject())
            pose = static_cast<int>(other->getSoldierPose());
        std::string victim("-");
        IAIPlayer* const player =
            static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getPlayerFromId(other->getPlayerId());
        if (player)
            victim = player->getName();
        char details[320];
        std::snprintf(details, sizeof(details),
                      "veh=%s speed=%.1f where=%s gap=%.2f braking=%d limit=%.1f pose=%d moveStatus=%d steering=%d "
                      "victimTarget=%d victimSpeed=%.1f victim=%s pos=%.0f,%.0f,%.0f",
                      info->getName().c_str(), speed, where, gap, (soldierLimit < 9999.0f) ? 1 : 0,
                      (soldierLimit < 9999.0f) ? soldierLimit : -1.0f, pose,
                      static_cast<BotMain*>(bot)->getMoveToStatus(), steering, victimTarget, victimSpeed,
                      victim.c_str(), position.x, position.y, position.z);
        openbf2runover::event("contact", now, side, bot->getPlayer()->getName(), bot->getBotId(),
                          bot->getPlayer()->getId(), details, 1);
    }
}

} // namespace

// ELF 0x2AF110. Shortens the free space ahead (`front`) and behind (`back`) of `origin` along the
// unit direction `direction` by the obstacles the bot's navigation has collected: each other
// non-soldier object with a physical part (except `ignore` and the bot's own vehicle) whose
// smallest-radius sphere crosses the line within the current space limits the space to the
// sphere's near intersection.
void CommonControls::updateSpaceWithObstacles(Bot* bot, const Vec3& origin, const Vec3& direction, float& front,
                                              float& back, unsigned int ignore)
{
#if DEDICATED && !defined(_MSC_VER)
    InformationManager* const manager=informationManager;
    Information* const self=manager->getInformation(bot->getCurrentEquipment());
#else
    Information* const self = lookupInformation(bot->getCurrentEquipment());
#endif
    BotNavigation* const navigation = bot->getBotNavigation();
    const std::vector<unsigned int>& obstacles = navigation->getObstacles();
    for (unsigned int i = 0; i < obstacles.size(); ++i)
    {
        const unsigned int handle = obstacles[i];
        if (handle == ignore)
            continue;
        Information* const obstacle = lookupInformation(handle);
        if (self == obstacle || obstacle == 0)
            continue;
        IPIPhysical* const physical = obstacle->getPhysical();
        if (physical == 0 || obstacle->isOfType(ITSoldier))
            continue;
        const float radius = physical->getSmallestRadius();
        const Vec3& position = obstacle->getPosition();
#if DEDICATED && !defined(_MSC_VER)
        obstacle_space_arithmetic::update(position,origin,direction,radius,front,back);
#else
        Vec3 offset;
        offset.x = position.x - origin.x;
        offset.y = position.y - origin.y;
        offset.z = position.z - origin.z;
        const float along = direction.x * offset.x + direction.y * offset.y + direction.z * offset.z;
        if (along > 0.0f)
        {
            if (!(along > radius + front))
            {
                Vec3 perpendicular;
                perpendicular.x = offset.x - direction.x * along;
                perpendicular.y = offset.y - direction.y * along;
                perpendicular.z = offset.z - direction.z * along;
                const float distance = std::sqrt(perpendicular.x * perpendicular.x + perpendicular.y * perpendicular.y
                                                 + perpendicular.z * perpendicular.z);
                if (!(distance > radius))
                {
                    const float half = std::sqrt(radius * radius - distance * distance);
                    const float space = along - half;
                    if (!(space > front))
                        front = space;
                }
            }
        }
        else if (!(-along > radius + back))
        {
            Vec3 perpendicular;
            perpendicular.x = offset.x - direction.x * along;
            perpendicular.y = offset.y - direction.y * along;
            perpendicular.z = offset.z - direction.z * along;
            const float distance = std::sqrt(perpendicular.x * perpendicular.x + perpendicular.y * perpendicular.y
                                             + perpendicular.z * perpendicular.z);
            if (!(distance > radius))
            {
                const float half = std::sqrt(radius * radius - distance * distance);
                const float space = -along - half;
                if (!(space > back))
                    back = space;
            }
        }
#endif
    }
}

// ELF 0x2AF500. Picks the obstacle the vehicle is about to hit. `forward` and `direction` are the
// unit heading and the desired direction (XZ), `velocity` the desired 2D velocity, `speed` its
// length and `speedSign` the sign of the forward speed (nothing is looked at while reversing).
// A candidate is a non-soldier obstacle within the look-ahead reach, ahead of the heading and
// within the combined radius of the heading line; the one closest to the line wins (low-angle
// ones only when they are the bot's collided object or there is none). With no candidate the
// collided object (`collided`, which also sets `collidedSeen` when it is still an obstacle) is
// kept. For the winner the body writes `dotForward` (its direction against the heading),
// `angleToObstacle`, `outOfOurWay` / `passing` (whether the heading / desired line clear its
// avoid circle), `touching`, the tangent angle `avoidAngle` (`tangentAngle` the direction to it),
// or, inside the avoid circle, the angle to the side's perpendicular (`tangentAngle` -666), and
// `obstacle`. Returns whether an obstacle was chosen; when the desired direction already leads
// away from it both handles are cleared and false is returned.
// [CHOSEN, not recovered] With openbf2.sv.ai.bot.vehicleSoldierSteer friendly soldiers are candidates
// too (steerAroundSoldier above).
bool CommonControls::checkCollisions(Bot* bot, Information* info, IPIPhysical* physical, const Vec2& forward,
                                     float& dotForward, float& angleToObstacle, bool& outOfOurWay,
                                     const Vec2& velocity, const Vec2& direction, float speed, bool& passing,
                                     unsigned int& obstacle, unsigned int& collided, bool& collidedSeen,
                                     float& avoidAngle, float& tangentAngle, float speedSign, bool& touching,
                                     AvoidSide side, bool tight)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace tick_arithmetic;
    static float obstacleRadiusTweak=.8f,outOfOurWayTweak=.7f;
    IPIMobile* const mobile=info->getMobile();
    const float radius=physical->getRadius();
    BotNavigation* const navigation=bot->getBotNavigation();
    const std::vector<unsigned int>& obstacles=navigation->getObstacles();
    float bestDistanceSqr=99999;
    dotForward=0;
    collidedSeen=false;
    unsigned int best=0xFFFFFFFFu;
    for (unsigned int i=0;i<obstacles.size();++i) {
        const unsigned int handle=obstacles[i];
        if (collided!=0xFFFFFFFFu && collided==handle) collidedSeen=true;
        if (0>speedSign) continue;
        Information* const other=lookupInformation(handle);
        if (info==other || !other) continue;
        IPIPhysical* const otherPhysical=other->getPhysical();
        if (!otherPhysical || other->isOfType(ITSoldier)) continue;
        const float combined=bf2x87::store(wide(otherPhysical->getRadius())+wide(radius));
        const Vec3& ownPosition=info->getPosition();
        const Vec3& otherPosition=other->getPosition();
        const R x=wide(otherPosition.x)-wide(ownPosition.x),
                y=wide(otherPosition.y)-wide(ownPosition.y),z=wide(otherPosition.z)-wide(ownPosition.z);
        const Vec2 offset={bf2x87::store(x),bf2x87::store(z)};
        const float distanceSqr=bf2x87::store(z*z+(y*y+x*x));
        const Vec3& ownSpeed=mobile->getSpeed();
        const Vec3 facing=info->getFaceing();
        const R minimum=radius>5 ? wide(radius) : wide(5);
        const R reach=(tick_arithmetic::forward(ownSpeed,facing)*wide(1)+minimum)+wide(combined);
        if (wide(distanceSqr)>reach*reach) continue;
        if (wide(distanceSqr)>wide(speed)*wide(speed)) {
            const R px=wide(offset.x)-wide(velocity.x),py=wide(offset.y)-wide(velocity.y);
            if (px*px+py*py>wide(combined)*wide(combined)) continue;
        }
        R along=dot2(forward,offset);
        if (wide(0)>along) continue;
        const R length=bf2x87::rootFloat(wide(offset.x)*wide(offset.x)+wide(offset.y)*wide(offset.y));
        // ELF 002AF8ED..002AF928: the fallback spills along while calling sqrtf.
        if (bf2x87::isNaN(length)) along=wide(bf2x87::store(along));
        const R cosine=along/length;
        const R px=wide(offset.x)-wide(forward.x)*along,
                py=wide(offset.y)-wide(forward.y)*along;
        const R perpendicular=px*px+py*py;
        if (perpendicular>wide(combined)*wide(combined)) continue;
        if (wide(.5f)>cosine && collided!=handle && collided!=0xFFFFFFFFu) continue;
        if (wide(bestDistanceSqr)>perpendicular) {
            bestDistanceSqr=bf2x87::store(perpendicular);
            best=handle;
        }
    }
    if (best==0xFFFFFFFFu) {
        if (collidedSeen) {
            const unsigned int handle=collided;
            best=lookupInformation(handle) ? handle : best;
        }
        if (best==0xFFFFFFFFu) return false;
    }
    Information* const target=lookupInformation(best);
    if (!target) return best!=0xFFFFFFFFu;
    IPIPhysical* const targetPhysical=target->getPhysical();
    IPIMobile* const targetMobile=target->getMobile();
    if (targetMobile) targetMobile->getSpeedMagnitude();
    const R liveRadius=wide(targetPhysical->getRadius())*wide(obstacleRadiusTweak)+wide(radius);
    const float avoidRadius=bf2x87::store(liveRadius);
    const float avoidRadiusSqr=bf2x87::store(liveRadius*liveRadius);
    const Vec2 ownPosition={info->getPosition().x,info->getPosition().z};
    const Vec2 targetPosition={target->getPosition().x,target->getPosition().z};
    const R x=wide(targetPosition.x)-wide(ownPosition.x),y=wide(targetPosition.y)-wide(ownPosition.y);
    Vec2 toTarget={bf2x87::store(x),bf2x87::store(y)};
    const float distance=bf2x87::store(bf2x87::rootFloat(x*x+y*y));
    if (1e-05f>distance) return false;
    const R inverse=wide(1)/wide(distance);
    const R nx=wide(toTarget.x)*inverse,ny=inverse*wide(toTarget.y);
    toTarget.x=bf2x87::store(nx); toTarget.y=bf2x87::store(ny);
    dotForward=bf2x87::store(ny*wide(forward.y)+nx*wide(forward.x));
    touching=wide(targetPhysical->getRadius())+wide(radius)>wide(distance);
    Vec2 ahead=ownPosition;
    const float aheadTime=tight ? .25f : .5f;
    ahead.x=bf2x87::store(wide(aheadTime)*wide(mobile->getSpeed().x)+wide(ahead.x));
    const Vec3& currentSpeed=mobile->getSpeed();
    const R ax=wide(targetPosition.x)-wide(ahead.x);
    const R ayPosition=wide(aheadTime)*wide(currentSpeed.z)+wide(ahead.y);
    ahead.y=bf2x87::store(ayPosition);
    const R ay=wide(targetPosition.y)-ayPosition;
    Vec2 toTargetAhead={bf2x87::store(ax),bf2x87::store(ay)};
    const R aheadDistance=bf2x87::rootFloat(ax*ax+ay*ay);
    const R aheadInverse=wide(1)/aheadDistance;
    const R anx=wide(toTargetAhead.x)*aheadInverse,any=aheadInverse*wide(toTargetAhead.y);
    toTargetAhead.x=bf2x87::store(anx); toTargetAhead.y=bf2x87::store(any);
    if (wide(avoidRadius)>aheadDistance) {
        Vec2 sideDirection={};
        if (side==static_cast<AvoidSide>(2)) {
            sideDirection.x=bf2x87::store(any); sideDirection.y=bf2x87::store(-anx);
        } else {
            sideDirection.x=bf2x87::store(-any); sideDirection.y=bf2x87::store(anx);
        }
        avoidAngle=bf2x87::store(getSignedDiffAngleToDir(forward,sideDirection));
        tangentAngle=-666;
    } else {
        const R ratio=clamp(wide(avoidRadius)/aheadDistance);
        avoidAngle=bf2x87::libAsinfStored(bf2x87::store(ratio)); // ELF 002AFEA2
        const R angle=getSignedDiffAngleToDir(forward,toTargetAhead);
        tangentAngle=bf2x87::store(angle);
        avoidAngle=bf2x87::store(side==static_cast<AvoidSide>(2) ? angle+wide(avoidAngle) : angle-wide(avoidAngle));
    }
    outOfOurWay=projectionMiss(forward,wide(dotForward),distance,ownPosition,targetPosition)
        >wide(avoidRadiusSqr)*wide(outOfOurWayTweak);
    const R alongDesired=dot2(toTarget,direction);
    bool clear=projectionMiss(direction,alongDesired,distance,ownPosition,targetPosition)>wide(avoidRadiusSqr);
    if (!clear && wide(-.1f)>alongDesired && speedSign>0) clear=true;
    passing=clear;
    if (wide(0)>dot2(toTarget,direction) && dot2(forward,direction)>wide(0)) {
        collided=0xFFFFFFFFu;
        passing=true;
        obstacle=0xFFFFFFFFu;
        outOfOurWay=true;
        return false;
    }
    const float headingDot=bf2x87::store(dot2(forward,direction));
    if (std::fabs(headingDot)>.85f) angleToObstacle=bf2x87::store(getSignedDiffAngleToDir(direction,toTarget));
    else angleToObstacle=bf2x87::store(getSignedDiffAngleToDir(forward,toTarget));
    obstacle=best;
    return best!=0xFFFFFFFFu;
#else
    static float radiusTweak = 0.9f;           // .data 0x4BCB84, not read by the body
    static float obstacleRadiusTweak = 0.8f;   // .data 0x4BCB88
    static float outOfOurWayTweak = 0.7f;      // .data 0x4BCB8C
    (void)radiusTweak;

    IPIMobile* const mobile = info->getMobile();
    const float radius = physical->getRadius();
    BotNavigation* const navigation = bot->getBotNavigation();
    const std::vector<unsigned int>& obstacles = navigation->getObstacles();
    float bestDistanceSqr = 99999.0f;
    dotForward = 0.0f;
    collidedSeen = false;
    const float lookAheadTime = 1.0f;
    unsigned int best = 0xFFFFFFFFu;
    for (unsigned int i = 0; i < obstacles.size(); ++i)
    {
        const unsigned int handle = obstacles[i];
        if (collided != 0xFFFFFFFFu && collided == handle)
            collidedSeen = true;
        if (0.0f > speedSign)
            continue;
        Information* const other = lookupInformation(handle);
        if (info == other || other == 0)
            continue;
        IPIPhysical* const otherPhysical = other->getPhysical();
        // [CHOSEN, not recovered] vehicleSoldierSteer keeps a friendly soldier (vanilla: every soldier
        // is skipped).
        if (otherPhysical == 0 || (other->isOfType(ITSoldier) && !steerAroundSoldier(bot, info, other)))
            continue;
        const float combinedRadius = otherPhysical->getRadius() + radius;
        const Vec3& ownPosition = info->getPosition();
        const Vec3& otherPosition = other->getPosition();
        Vec3 offset;
        offset.x = otherPosition.x - ownPosition.x;
        offset.y = otherPosition.y - ownPosition.y;
        offset.z = otherPosition.z - ownPosition.z;
        Vec2 offset2;
        offset2.x = offset.x;
        offset2.y = offset.z;
        const float distanceSqr = offset.x * offset.x + offset.y * offset.y + offset.z * offset.z;
        const Vec3& ownSpeed = mobile->getSpeed();
        const Vec3 facing = info->getFaceing();
        const float minimumReach = (radius > 5.0f) ? radius : 5.0f;
        const float reach = (facing.x * ownSpeed.x + facing.y * ownSpeed.y + facing.z * ownSpeed.z) * lookAheadTime
                            + minimumReach + combinedRadius;
        if (distanceSqr > reach * reach)
            continue;
        if (distanceSqr > speed * speed)
        {
            Vec2 predicted;
            predicted.x = offset2.x - velocity.x;
            predicted.y = offset2.y - velocity.y;
            if (predicted.x * predicted.x + predicted.y * predicted.y > combinedRadius * combinedRadius)
                continue;
        }
        const float along = forward.x * offset2.x + forward.y * offset2.y;
        if (0.0f > along)
            continue;
        const float length = std::sqrt(offset2.x * offset2.x + offset2.y * offset2.y);
        const float cosine = along / length;
        Vec2 perpendicular;
        perpendicular.x = offset2.x - forward.x * along;
        perpendicular.y = offset2.y - forward.y * along;
        const float perpendicularSqr = perpendicular.x * perpendicular.x + perpendicular.y * perpendicular.y;
        if (perpendicularSqr > combinedRadius * combinedRadius)
            continue;
        if (0.5f > cosine && collided != handle && collided != 0xFFFFFFFFu)
            continue;
        if (bestDistanceSqr > perpendicularSqr)
        {
            bestDistanceSqr = perpendicularSqr;
            best = handle;
        }
    }
    if (best == 0xFFFFFFFFu)
    {
        if (collidedSeen)
        {
            const unsigned int handle = collided;
            best = lookupInformation(handle) ? handle : best;
        }
        if (best == 0xFFFFFFFFu)
            return false;
    }
    Information* const target = lookupInformation(best);
    if (target == 0)
        return best != 0xFFFFFFFFu;
    if (target->isOfType(ITSoldier))
    {
        const unsigned int team = openbf2runover::sideIndex(bot->getSide());
        ++openbf2runover::stats().steerSoldier[team];
        ++openbf2runover::templateStats(team)[info->getName()].steerSoldier;
    }
    IPIPhysical* const targetPhysical = target->getPhysical();
    IPIMobile* const targetMobile = target->getMobile();
    if (targetMobile)
        targetMobile->getSpeedMagnitude();   // result discarded
    const float avoidRadius = targetPhysical->getRadius() * obstacleRadiusTweak + radius;
    const float avoidRadiusSqr = avoidRadius * avoidRadius;
    Vec2 ownPosition;
    ownPosition.x = info->getPosition().x;
    ownPosition.y = info->getPosition().z;
    Vec2 targetPosition;
    targetPosition.x = target->getPosition().x;
    targetPosition.y = target->getPosition().z;
    Vec2 toTarget;
    toTarget.x = targetPosition.x - ownPosition.x;
    toTarget.y = targetPosition.y - ownPosition.y;
    const float distance = std::sqrt(toTarget.x * toTarget.x + toTarget.y * toTarget.y);
    if (1e-05f > distance)
        return false;
    const float inverse = 1.0f / distance;
    toTarget.x = toTarget.x * inverse;
    toTarget.y = inverse * toTarget.y;
    dotForward = toTarget.x * forward.x + toTarget.y * forward.y;
    touching = targetPhysical->getRadius() + radius > distance;
    Vec2 ahead = ownPosition;
    const float aheadTime = tight ? 0.25f : 0.5f;
    ahead.x = aheadTime * mobile->getSpeed().x + ahead.x;
    ahead.y = aheadTime * mobile->getSpeed().z + ahead.y;
    Vec2 toTargetAhead;
    toTargetAhead.x = targetPosition.x - ahead.x;
    toTargetAhead.y = targetPosition.y - ahead.y;
    const float aheadDistance = std::sqrt(toTargetAhead.x * toTargetAhead.x + toTargetAhead.y * toTargetAhead.y);
    const float aheadInverse = 1.0f / aheadDistance;
    toTargetAhead.x = toTargetAhead.x * aheadInverse;
    toTargetAhead.y = aheadInverse * toTargetAhead.y;
    if (avoidRadius > aheadDistance)
    {
        // 0x2AFBAD: inside the avoid circle - steer along the side's perpendicular.
        Vec2 sideDirection;
        sideDirection.x = 0.0f;
        sideDirection.y = 0.0f;
        if (side == static_cast<AvoidSide>(2))
        {
            sideDirection.x = toTargetAhead.y;
            sideDirection.y = -toTargetAhead.x;
        }
        else
        {
            sideDirection.x = -toTargetAhead.y;
            sideDirection.y = toTargetAhead.x;
        }
        avoidAngle = getSignedDiffAngleToDir(forward, sideDirection);
        tangentAngle = -666.0f;
    }
    else
    {
        // 0x2AFE7D: the tangent past the avoid circle.
        const float ratio = avoidRadius / aheadDistance;
        float clamped = ratio;
        if (-1.0f > ratio)
            clamped = -1.0f;
        else if (ratio > 1.0f)
            clamped = 1.0f;
        avoidAngle =
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libAsinfStored
#else
std::asin
#endif
(clamped);
        // ELF 002AFEBF..002AFEE9 stores a copy to tangentAngle without popping ST(0).
        const CoordinateScalar angle = getSignedDiffAngleToDir(forward, toTargetAhead);
        tangentAngle = angle;
        if (side == static_cast<AvoidSide>(2))
            avoidAngle = angle + avoidAngle;
        else
            avoidAngle = angle - avoidAngle;
    }
    // 0x2AFC06: do the heading line and the desired line clear the target?
    Vec2 headingPoint;
    headingPoint.x = forward.x * dotForward * distance + ownPosition.x;
    headingPoint.y = dotForward * forward.y * distance + ownPosition.y;
    const float headingX = headingPoint.x - targetPosition.x;
    const float headingY = headingPoint.y - targetPosition.y;
    outOfOurWay = headingX * headingX + headingY * headingY > avoidRadiusSqr * outOfOurWayTweak;
    const float alongDesired = toTarget.x * direction.x + toTarget.y * direction.y;
    Vec2 desiredPoint;
    desiredPoint.x = direction.x * alongDesired * distance + ownPosition.x;
    desiredPoint.y = direction.y * alongDesired * distance + ownPosition.y;
    const float desiredX = desiredPoint.x - targetPosition.x;
    const float desiredY = desiredPoint.y - targetPosition.y;
    bool clear = false;
    if (desiredX * desiredX + desiredY * desiredY > avoidRadiusSqr)
        clear = true;
    else if (-0.1f > alongDesired && speedSign > 0.0f)
        clear = true;
    passing = clear;
    if (0.0f > toTarget.x * direction.x + toTarget.y * direction.y
        && forward.x * direction.x + forward.y * direction.y > 0.0f)
    {
        // 0x2AFD88: the desired direction already leads away from it.
        collided = 0xFFFFFFFFu;
        passing = true;
        obstacle = 0xFFFFFFFFu;
        outOfOurWay = true;
        return false;
    }
    const float headingDot = forward.x * direction.x + forward.y * direction.y;
    if (std::fabs(headingDot) > 0.85f)
        angleToObstacle = getSignedDiffAngleToDir(direction, toTarget);
    else
        angleToObstacle = getSignedDiffAngleToDir(forward, toTarget);
    obstacle = best;
    return best != 0xFFFFFFFFu;
#endif
}

// ELF 0x2AFF80. The speed limit for following the slowest vehicle ahead. At or below 2 m/s
// (`speed` is the signed forward speed) nothing is checked and 9999 is returned. Otherwise every
// obstacle whose sphere lies on the projected path within 15 m is rated by its speed along our
// heading minus 1 (at least 0); vehicles beyond 8 m (maxDist) or crossing our path count only
// when the relative speed is above 10 m/s, which also rates -20 and sets `stop` while the bot has
// no move-to status. The lowest rating is returned and its handle stored as the bot's slow-down
// target; a same-side object within 5 m (or a soldier ahead) is honked at when we carry a driver.
// [CHOSEN, not recovered] With openbf2.sv.ai.bot.vehicleSoldierBrake the result is also capped by the
// friendly soldier speed limit (friendlySoldierSpeedLimit above), at any speed.
float CommonControls::checkSlowDown(Bot* bot, Information* info, const Vec3& velocity, float speed,
                                    const Vec3& position, bool& stop)
{
#if DEDICATED && !defined(_MSC_VER)
    using bf2x87::wide;
    using R=bf2x87::Real;
#endif
    static float maxDist = 8.0f;   // .data 0x4BCB90

    stop = false;
    // [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.vehicleSoldierBrake (0 = vanilla). It is
    // checked before vanilla's 2 m/s return, so it also covers starting off and reversing; below that
    // speed vanilla never horns, so the soldier brake horns at the nearest friendly soldier itself.
    float soldierLimit = 9999.0f;
    const double now = static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
    openbf2runover::report(now);
    const int side = bot->getSide();
    const unsigned int team = openbf2runover::sideIndex(side);
    openbf2runover::EventState* const state = openbf2runover::eventState(bot->getBotId());
    // The time since the previous call (at most 0.5 s) for the brakeSec / stopSec / steerSec counters.
    double step = 0.0;
    if (state)
    {
        step = now - state->lastSlowDown;
        if (step > 0.5 || 0.0 > step)
            step = 0.0;
        state->lastSlowDown = now;
    }
    openbf2runover::TemplateStats* vehicleStats = 0;
    if (openbf2runover::settings())
    {
        vehicleStats = &openbf2runover::templateStats(team)[info->getName()];
        vehicleStats->driveSec += step;
        const unsigned int collided = static_cast<BotMain*>(bot)->getCollidedObject();
        Information* const collidedInfo = (collided != 0xFFFFFFFFu) ? lookupInformation(collided) : 0;
        const bool steeringSoldier = collidedInfo && collidedInfo->isOfType(ITSoldier);
        if (steeringSoldier)
        {
            vehicleStats->steerSec += step;
            openbf2runover::stats().steerSec[team] += step;
        }
        // R1 drive leg: a new leg when the bot is in another vehicle than its open leg.
        openbf2runover::sweepLegs(now);
        if (openbf2runover::Leg* const leg = openbf2runover::leg(bot->getBotId()))
        {
            const unsigned int vehicle = info->isPrimary() ? bot->getCurrentEquipment() : info->getPrimaryObject(side);
            const Vec3& legPosition = info->getPosition();
            if (leg->vehicle != vehicle)
            {
                if (leg->vehicle != 0xFFFFFFFFu)
                    openbf2runover::closeLeg(bot->getBotId(), "switch");
                leg->vehicle = vehicle;
                leg->vehicleName = info->getName();
                leg->botName = bot->getPlayer()->getName();
                leg->side = side;
                leg->playerId = bot->getPlayer()->getId();
                leg->start = now;
                leg->startPos[0] = leg->lastPos[0] = legPosition.x;
                leg->startPos[1] = leg->lastPos[1] = legPosition.y;
                leg->startPos[2] = leg->lastPos[2] = legPosition.z;
                leg->dist = leg->brakeSec = leg->stopSec = leg->steerSec = leg->otherSec = leg->sweepSec = 0.0;
                leg->contacts = 0;
            }
            else
            {
                const float dx = legPosition.x - leg->lastPos[0];
                const float dy = legPosition.y - leg->lastPos[1];
                const float dz = legPosition.z - leg->lastPos[2];
                leg->dist += std::sqrt(dx * dx + dy * dy + dz * dz);
                leg->lastPos[0] = legPosition.x;
                leg->lastPos[1] = legPosition.y;
                leg->lastPos[2] = legPosition.z;
                if (steeringSoldier)
                    leg->steerSec += step;
            }
            leg->last = now;
            leg->lastEv = openbf2runover::evTime(now);
            if (leg->start == now)
                leg->startEv = leg->lastEv;
        }
    }
    if (openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierBrake, side, 0.0f) > 0.0f)
    {
        Information* nearestSoldier = 0;
        float nearestGap = 99999.0f;
        soldierLimit = friendlySoldierSpeedLimit(bot, info, velocity, speed, position, nearestSoldier, nearestGap);
        const bool limited = soldierLimit < 9999.0f;
        const bool stopped = limited && !(soldierLimit > 0.0f);
        if (limited)
        {
            ++openbf2runover::stats().brakeLimited[team];
            if (stopped)
                ++openbf2runover::stats().brakeStopped[team];
        }
        if (limited && vehicleStats)
        {
            vehicleStats->brakeSec += step;
            if (stopped)
                vehicleStats->stopSec += step;
            if (openbf2runover::Leg* const leg = openbf2runover::leg(bot->getBotId()))
            {
                if (stopped)
                    leg->stopSec += step;
                else
                    leg->brakeSec += step;
            }
        }
        if (state)
        {
            if (limited)
            {
                state->lastBrakeTime = now;
                openbf2runover::stats().brakeSec[team] += step;
                if (stopped)
                    openbf2runover::stats().stopSec[team] += step;
            }
            // Event lines (runOverLog 2) when a brake episode starts, reaches 0 and ends.
            if ((limited != state->braking || (stopped && !state->stopped)) && openbf2runover::logLevel() >= 2)
            {
                std::string victim("-");
                if (nearestSoldier)
                {
                    IAIPlayer* const player = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)
                                                  ->getPlayerFromId(nearestSoldier->getPlayerId());
                    if (player)
                        victim = player->getName();
                }
                const Vec3 ownPosition = info->getPosition();
                char details[256];
                if (!limited)
                    std::snprintf(details, sizeof(details), "speed=%.1f dur=%.1f pos=%.0f,%.0f,%.0f", speed,
                                  now - state->brakeStart, ownPosition.x, ownPosition.y, ownPosition.z);
                else
                    std::snprintf(details, sizeof(details),
                                  "speed=%.1f limit=%.1f gap=%.1f victim=%s pos=%.0f,%.0f,%.0f", speed, soldierLimit,
                                  nearestGap, victim.c_str(), ownPosition.x, ownPosition.y, ownPosition.z);
                const char* const ev = !limited ? "brakeEnd" : (stopped && !state->stopped ? "stop" : "brake");
                openbf2runover::event(ev, now, side, bot->getPlayer()->getName(), bot->getBotId(),
                          bot->getPlayer()->getId(), details);
            }
            if (limited && !state->braking)
                state->brakeStart = now;
            state->braking = limited;
            state->stopped = stopped;
        }
        if (2.0f >= speed && nearestSoldier && info->getUnit()->isOccupied())
        {
            ++openbf2runover::stats().brakeHorns[team];
            bot->getCommunicationAgent()->honkHorn(nearestSoldier);
        }
    }
    // [CHOSEN, not recovered] vehicleSoldierSweep: the yaw rate from the facing change since the previous
    // call; a soldier in the predicted hull box stops the vehicle (limit 0).
    const float sweep = openbf2runover::value(OpenBF2AiRunOverSettings::kVehicleSoldierSweep, side, 0.0f);
    {
        const Vec3 facing = info->getFaceing();
        const float facingLength = std::sqrt(facing.x * facing.x + facing.z * facing.z);
        float yawRate = 0.0f;
        if (state && facingLength > 1e-05f)
        {
            const float fx = facing.x / facingLength;
            const float fz = facing.z / facingLength;
            if (step > 0.0 && (state->lastFacingX != 0.0f || state->lastFacingZ != 0.0f))
            {
                const float crossY = state->lastFacingX * fz - state->lastFacingZ * fx;
                const float dotXZ = state->lastFacingX * fx + state->lastFacingZ * fz;
                yawRate = std::atan2(crossY, dotXZ) / static_cast<float>(step);
            }
            state->lastFacingX = fx;
            state->lastFacingZ = fz;
        }
        if (sweep > 0.0f)
        {
            if (Information* const swept = sweepSoldier(bot, info, sweep, yawRate))
            {
                soldierLimit = 0.0f;
                ++openbf2runover::stats().sweepStops[team];
                if (openbf2runover::Leg* const leg = openbf2runover::leg(bot->getBotId()))
                    leg->sweepSec += step;
                if (info->getUnit()->isOccupied() && 2.0f >= std::fabs(speed))
                    bot->getCommunicationAgent()->honkHorn(swept);
                if (state && openbf2runover::logLevel() >= 2 && now - state->lastSweepLog >= 2.0)
                {
                    state->lastSweepLog = now;
                    const Vec3 ownPosition = info->getPosition();
                    char details[192];
                    std::snprintf(details, sizeof(details), "veh=%s speed=%.1f yawRate=%.2f pos=%.0f,%.0f,%.0f",
                                  info->getName().c_str(), speed, yawRate, ownPosition.x, ownPosition.y,
                                  ownPosition.z);
                    openbf2runover::event("sweep", now, side, bot->getPlayer()->getName(), bot->getBotId(),
                                          bot->getPlayer()->getId(), details);
                }
            }
        }
    }
    // ev=contact (runOverLog 1): also with every effect off, so a vanilla team can be measured.
    if (std::fabs(speed) > 2.0f && openbf2runover::logLevel() >= 1)
        contactCheck(bot, info, speed, soldierLimit, now, state, vehicleStats);
    if (2.0f >= speed)
        return soldierLimit;
    BotNavigation* const navigation = bot->getBotNavigation();
    const std::vector<unsigned int>& obstacles = navigation->getObstacles();
    const Vec3 facing = info->getFaceing();
    const Vec3 facingAgain = info->getFaceing();
#if DEDICATED && !defined(_MSC_VER)
    const R facingDot=tick_arithmetic::forward(velocity,facingAgain);
#else
    const float facingDot = facingAgain.x * velocity.x + facingAgain.y * velocity.y + facingAgain.z * velocity.z;
#endif
    float sign = 1.0f;
    if (!(facingDot > 0.0f))
        sign = (0.0f > facingDot) ? -1.0f : 0.0f;
    Vec3 heading;
    heading.x = facing.x * sign;
    heading.y = facing.y * sign;
    heading.z = sign * facing.z;
    float lowest = 9999.0f;
    unsigned int lowestHandle = 0xFFFFFFFFu;
    Information* honkTarget = 0;
    IPIPhysical* const ownPhysical = info->getPhysical();
    IPIMobile* const ownMobile = info->getMobile();
    const float zero = 0.0f;
    for (unsigned int i = 0; i < obstacles.size(); ++i)
    {
        Information* const other = lookupInformation(obstacles[i]);
        if (other == 0 || other == info)
            continue;
        IPIPhysical* const otherPhysical = other->getPhysical();
        if (otherPhysical == 0)
            continue;
        if (other->isOfType(ITSoldier) && 0.0f >= otherPhysical->getHealth())
            continue;
        IPIMobile* const otherMobile = other->getMobile();
        if (otherMobile == 0)
            continue;
        Information* const changeTarget = lookupInformation(bot->getChangeTarget());
        if (changeTarget && !changeTarget->isPrimary()
            && changeTarget->getPrimaryObject(bot->getSide()) == obstacles[i])
            continue;
        // 0x2B01AB: the centre of the other's sphere.
        Vec3 offset;
        offset.x = offset.y = offset.z = zero;
        const Mat4& transformation = other->getTransformation();
        const Vec3 local = otherPhysical->getSphereLocalOffset();
        const float* const m = transformation.m;
#if DEDICATED && !defined(_MSC_VER)
        offset.x=bf2x87::store((wide(m[4])*wide(local.y)+wide(m[0])*wide(local.x))+wide(m[8])*wide(local.z));
        offset.y=bf2x87::store((wide(m[5])*wide(local.y)+wide(m[1])*wide(local.x))+wide(m[9])*wide(local.z));
        offset.z=bf2x87::store((wide(m[6])*wide(local.y)+wide(m[2])*wide(local.x))+wide(m[10])*wide(local.z));
#else
        offset.x = m[0] * local.x + m[4] * local.y + m[8] * local.z;
        offset.y = m[1] * local.x + m[5] * local.y + m[9] * local.z;
        offset.z = m[2] * local.x + m[6] * local.y + m[10] * local.z;
#endif
        const Vec3& otherPosition = other->getPosition();
        Vec3 centre;
#if DEDICATED && !defined(_MSC_VER)
        const R cx=wide(offset.x)+wide(otherPosition.x),cy=wide(offset.y)+wide(otherPosition.y),
                cz=wide(offset.z)+wide(otherPosition.z);
        centre={bf2x87::store(cx),bf2x87::store(cy),bf2x87::store(cz)};
        const R x=cx-wide(position.x),y=cy-wide(position.y),z=cz-wide(position.z);
        Vec3 toCentre={bf2x87::store(x),bf2x87::store(y),bf2x87::store(z)};
        float distance=bf2x87::store(bf2x87::rootFloat(z*z+(y*y+x*x)));
#else
        centre.x = offset.x + otherPosition.x;
        centre.y = offset.y + otherPosition.y;
        centre.z = offset.z + otherPosition.z;
        Vec3 toCentre;
        toCentre.x = centre.x - position.x;
        toCentre.y = centre.y - position.y;
        toCentre.z = centre.z - position.z;
        float distance = std::sqrt(toCentre.x * toCentre.x + toCentre.y * toCentre.y + toCentre.z * toCentre.z);
#endif
        const float otherRadius = otherPhysical->getSmallestRadius();
#if DEDICATED && !defined(_MSC_VER)
        const R liveRadii=wide(ownPhysical->getSmallestRadius())+wide(otherRadius);
#else
        const float radii = otherRadius + ownPhysical->getSmallestRadius();
#endif
        if (distance > 1e-05f)
        {
#if DEDICATED && !defined(_MSC_VER)
            const R inverse=wide(1)/wide(distance);
            toCentre.x=bf2x87::store(wide(toCentre.x)*inverse);
            toCentre.y=bf2x87::store(wide(toCentre.y)*inverse);
            toCentre.z=bf2x87::store(inverse*wide(toCentre.z));
#else
            const float inverse = 1.0f / distance;
            toCentre.x = toCentre.x * inverse;
            toCentre.y = toCentre.y * inverse;
            toCentre.z = inverse * toCentre.z;
#endif
        }
#if DEDICATED && !defined(_MSC_VER)
        distance=bf2x87::store(wide(distance)-liveRadii);
#else
        distance = distance - radii;
#endif
        if (distance > 15.0f)
            continue;
#if DEDICATED && !defined(_MSC_VER)
        const float radii=bf2x87::store(liveRadii);
#endif
#if DEDICATED && !defined(_MSC_VER)
        const float otherSpeed = bf2x87::store(otherMobile->getSpeedMagnitude()); // ELF 002B03A0
#else
        const float otherSpeed = otherMobile->getSpeedMagnitude();
#endif
#if DEDICATED && !defined(_MSC_VER)
        const R along=tick_arithmetic::forward(toCentre,heading);
        const R reach=wide(distance)+wide(radii);
        const R mx=wide(centre.x)-((wide(heading.x)*along)*reach+wide(position.x)),
                my=wide(centre.y)-((wide(heading.y)*along)*reach+wide(position.y)),
                mz=wide(centre.z)-((wide(heading.z)*along)*reach+wide(position.z));
        if (mz*mz+(my*my+mx*mx)>wide(radii)*wide(radii)) continue;
#else
        const float along = heading.x * toCentre.x + heading.y * toCentre.y + heading.z * toCentre.z;
        const float reach = distance + radii;
        Vec3 projected;
        projected.x = heading.x * along * reach + position.x;
        projected.y = heading.y * along * reach + position.y;
        projected.z = heading.z * along * reach + position.z;
        Vec3 miss;
        miss.x = centre.x - projected.x;
        miss.y = centre.y - projected.y;
        miss.z = centre.z - projected.z;
        if (miss.x * miss.x + miss.y * miss.y + miss.z * miss.z > radii * radii)
            continue;
#endif
        if (other->isOfType(ITSoldier))
        {
            // 0x2B049C: a soldier ahead is only a horn candidate.
            if (along > 0.0f && info->getSide() == other->getSide())
                honkTarget = other;
            continue;
        }
        if (0.75f > along)
        {
            if (!(2.0f > distance))
                continue;
            if (!(along > 0.0f))
                continue;
            if (!(otherSpeed > 2.0f))
                continue;
        }
        // 0x2B054C
        Vec3 otherVelocity = otherMobile->getSpeed();
        const bool moving = otherSpeed > 0.5f;
#if DEDICATED && !defined(_MSC_VER)
        const R liveRating=tick_arithmetic::forward(otherVelocity,heading)-wide(1);
        float rating=bf2x87::store(liveRating>wide(0) ? liveRating : wide(0));
#else
        float rating = heading.x * otherVelocity.x + heading.y * otherVelocity.y + heading.z * otherVelocity.z - 1.0f;
        if (!(rating > zero))
            rating = zero;
#endif
        if (moving)
        {
#if DEDICATED && !defined(_MSC_VER)
            const R inverse=wide(1)/wide(otherSpeed);
            otherVelocity.x=bf2x87::store(wide(otherVelocity.x)*inverse);
            otherVelocity.y=bf2x87::store(wide(otherVelocity.y)*inverse);
            otherVelocity.z=bf2x87::store(wide(otherVelocity.z)*inverse);
#else
            const float inverse = 1.0f / otherSpeed;
            otherVelocity.x = otherVelocity.x * inverse;
            otherVelocity.y = otherVelocity.y * inverse;
            otherVelocity.z = otherVelocity.z * inverse;
#endif
        }
        const Vec3& otherSpeedVector = otherMobile->getSpeed();
        const Vec3& ownSpeedVector = ownMobile->getSpeed();
#if DEDICATED && !defined(_MSC_VER)
        const bool fastApproach=tick_arithmetic::squared3(otherSpeedVector,ownSpeedVector)>wide(100);
#else
        Vec3 relative;
        relative.x = otherSpeedVector.x - ownSpeedVector.x;
        relative.y = otherSpeedVector.y - ownSpeedVector.y;
        relative.z = otherSpeedVector.z - ownSpeedVector.z;
        const bool fastApproach = relative.x * relative.x + relative.y * relative.y + relative.z * relative.z > 100.0f;
#endif
        if (fastApproach && static_cast<BotMain*>(bot)->getMoveToStatus() == 0)
        {
            rating = -20.0f;
            stop = true;
        }
        if (distance > maxDist && !fastApproach)
            continue;
#if DEDICATED && !defined(_MSC_VER)
        const R otherDot=tick_arithmetic::forward(otherVelocity,heading);
#else
        const float otherDot = otherVelocity.x * heading.x + otherVelocity.y * heading.y + otherVelocity.z * heading.z;
#endif
        if (moving && 0.6f > otherDot && otherDot > -0.75f && !fastApproach)
            continue;
        if (static_cast<BotMain*>(bot)->getIgnoreObstacles()
            && static_cast<BotMain*>(bot)->getCollidedObject() == obstacles[i] && !fastApproach)
            continue;
        if (info->getSide() == other->getSide() && 5.0f > distance)
            honkTarget = other;
        if (lowest > rating)
        {
            lowest = rating;
            lowestHandle = obstacles[i];
        }
    }
    if (honkTarget && info->getUnit()->isOccupied())
        bot->getCommunicationAgent()->honkHorn(honkTarget);
    static_cast<BotMain*>(bot)->setSlowDownToTarget(lowestHandle);
    // [CHOSEN, not recovered] Personal mod: R1 otherSec, the leg time vanilla's slow-down sets the limit.
    if (lowest < 9999.0f && !(lowest > soldierLimit) && openbf2runover::settings())
    {
        if (openbf2runover::Leg* const leg = openbf2runover::leg(bot->getBotId()))
            if (leg->vehicle != 0xFFFFFFFFu)
                leg->otherSec += step;
    }
    // [CHOSEN, not recovered] Personal mod: the soldier brake limit (9999 = vanilla).
    return (lowest > soldierLimit) ? soldierLimit : lowest;
}

} // namespace ai
} // namespace hfe
} // namespace dice
