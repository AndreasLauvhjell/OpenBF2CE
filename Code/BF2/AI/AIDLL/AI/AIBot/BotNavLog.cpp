// [TEMP] [CHOSEN, not recovered] AIDLL side of openbf2.sv.ai.bot.navLog. See BotNavLog.h and
// AI/AIInterface/OpenBF2AiNavLog.h. [RETIRE-WHEN: bot-nav-cause-found] test tree only.
//
// Two conditions, for a bot on foot (not seated, not parachuting, not swimming, not down):
//   circle: reported speed > 1 m/s while no path is active (BotNavigation::isActive false) and the bot has
//           moved less than half of what that speed would cover in 5 s (it goes round in a small area).
//   still:  reported speed < 0.3 m/s and under 1 m moved in 10 s while it sees an enemy.
// Lines (written by the engine writer, see OpenBF2BotNavLogConsole.cpp), body = snapshot():
//   [EV navStart]   the condition began for a bot.
//   [EV nav]        the same snapshot at most once per 2 s while it holds.
//   [EV navEnd]     it ended (duration, why, first and last position).
//   [EV navSample]  the snapshot of every bot on foot every 60 s (control).

#include "BotNavLog.h"

#include "BotMain.h"
#include "BotMemory.h"
#include "BotNavigation.h"
#include "SensingAgent.h"
#include "SquadMember.h"
#include "UrgencyMerger.h"
#include "../AIBotActionPlan/BAPStatement.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/OpenBF2AiNavLog.h"
#include "../../../../Core/ClassManager.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Math/Vec3.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <deque>
#include <list>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {
namespace navlog {

namespace {

const double kStep = 0.5;               // position samples
const double kCircleWindow = 5.0;
const double kStillWindow = 10.0;
const float kMovingSpeed = 1.0f;
const float kStillSpeed = 0.3f;
const double kLineEvery = 2.0;
const double kSampleEvery = 60.0;
const double kEndGrace = 2.0;           // the condition may drop this long without ending the episode
const double kRespawnGap = 3.0;

const OpenBF2AiNavLog* block()
{
    static const OpenBF2AiNavLog* cached = 0;
    static unsigned int misses = 0;
    if (!cached && classManager && (misses++ & 63u) == 0)
        cached = static_cast<const OpenBF2AiNavLog*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiNavLogName)));
    return cached;
}

struct Sample
{
    double time;
    float x, z;
};

struct BotState
{
    BotState() : lastSeen(-1.0), nextStep(0.0), nextSample(0.0), kind(0), since(0.0), lastTrue(0.0), lastLine(-100.0),
                 lines(0), startX(0.0f), startZ(0.0f), lastX(0.0f), lastZ(0.0f), maxAway(0.0f),
                 planTime(-1.0), planBehaviour(-1), planGot(true), planInitiated(true), planFromDecision(false),
                 planNulls(0), planOkTime(-1.0), eqType(-99), prevEq(-99), eqSince(0.0) {}
    double lastSeen, nextStep, nextSample;
    std::deque<Sample> ring;
    int kind;                       // 0 none, 1 circle, 2 still
    double since, lastTrue, lastLine;
    unsigned int lines;
    float startX, startZ, lastX, lastZ, maxAway;
    // the latest plan request (BotNavLog::planGenerated)
    double planTime;
    int planBehaviour;
    bool planGot, planInitiated, planFromDecision;
    unsigned int planNulls;         // requests without a plan since the episode began (or the bot spawned)
    double planOkTime;              // last time the bot was seen with an active plan
    int eqType, prevEq;             // equipment type now and before the last change (a vehicle seat, or the soldier)
    double eqSince;                 // when the equipment type changed
};

std::map<unsigned int, BotState>& states()
{
    static std::map<unsigned int, BotState> value;
    return value;
}

double now()
{
    return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
}

void put(std::string& text, const char* format, ...)
{
    // Measured first: a whole snapshot goes through here as one %s, so no fixed size is long enough.
    va_list args;
    va_start(args, format);
    const int length = std::vsnprintf(0, 0, format, args);
    va_end(args);
    if (length <= 0)
        return;
    std::vector<char> buffer(static_cast<std::size_t>(length) + 1);
    va_start(args, format);
    std::vsnprintf(&buffer[0], buffer.size(), format, args);
    va_end(args);
    text.append(&buffer[0], static_cast<std::size_t>(length));
}

void putClock(std::string& text)
{
    const std::time_t seconds = std::time(0);
    const std::tm* const local = std::localtime(&seconds);
    if (local)
        put(text, "clock=%02d:%02d:%02d ", local->tm_hour, local->tm_min, local->tm_sec);
}

const char* behaviourName(int index)
{
    static const char* const names[13] = { "Avoid", "MoveTo", "Idle", "Fire", "TakeCover", "Change", "Special",
                                           "Revive", "c4", "Special2", "Special3", "Random", "Triggerable" };
    return index >= 0 && index < 13 ? names[index] : "?";
}

float mapped(const io::PlayerInput* input, int index)
{
    return input && ((input->mappingFlags >> index) & 1ULL) ? input->inputs[index] : 0.0f;
}

float horizontal(float dx, float dz)
{
    return std::sqrt(dx * dx + dz * dz);
}

float degrees(float radians)
{
    return radians * 57.2957795f;
}

/// Everything about why the bot has no path, what it is doing instead, and what its inputs say.
std::string snapshot(BotMain* bot, Information* self, BotState& st, double t, float speed, float net5, float net10,
                     int enemiesSeen)
{
    std::string text;
    SquadMember* const member = bot->getSquadMember();
    put(text, "squad=%d leader=%d", member ? member->getSquadId() : -1, member && member->isSquadLeader() ? 1 : 0);

    // body and ground
    const Vec3& pos = self->getPosition();
    IPIPhysical* const physical = self->getPhysical();
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    float ground = 0.0f, water = 0.0f, slope = 0.0f;
    if (terrain)
    {
        ground = terrain->getHeight(pos.x, pos.z);
        water = terrain->getWaterLevel(pos.x, pos.z);
        slope = degrees(terrain->getSlope(pos.x, pos.z));
    }
    put(text, " pose=%d pos=%.1f,%.1f,%.1f speed=%.2f net5=%.1f net10=%.1f above=%.2f waterOver=%.2f slope=%.0f",
        static_cast<int>(self->getSoldierPose()), pos.x, pos.y, pos.z, speed, net5, net10, pos.y - ground,
        water - ground, slope);
    put(text, " inAir=%d inWater=%d", physical && physical->isInAir() ? 1 : 0, physical && physical->isInWater() ? 1 : 0);
    const Mat4& camera = *static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
    SensingAgent* const agent = bot->getSensingAgent();
    const Vec2& move = agent->getMoveDirection();
    put(text, " camYaw=%.0f moveDir=%.2f,%.2f", degrees(std::atan2(camera.m[8], camera.m[10])), move.x, move.y);

    // navigation: why is there no path
    BotNavigation* const nav = bot->getBotNavigation();
    const Vec3& goal = nav->getGoal();
    const float toGoalX = goal.x - pos.x;
    const float toGoalZ = goal.z - pos.z;
    put(text, " navActive=%d navAge=%.1f state=%d pathfinding=%d path=%d points=%u/%u searchActive=%d polySearch=%d "
              "pointReset=%d cluster=%d pending=%d botStuck=%d noProgress=%.1f",
        nav->isActive() ? 1 : 0, nav->navLogLastPathUpdate() < 0.0 ? -1.0 : t - nav->navLogLastPathUpdate(),
        nav->navLogState(), nav->navLogHasPathfinding() ? 1 : 0, nav->navLogHasPath() ? 1 : 0,
        nav->navLogCurrentPoint(), nav->navLogPointCount(), nav->isSearchActive() ? 1 : 0,
        nav->navLogPolygonSearchPending() ? 1 : 0, nav->navLogPointReset() ? 1 : 0, nav->navLogClusterSearch() ? 1 : 0,
        nav->isPathSearchPending() ? 1 : 0, bot->isBotStuck() ? 1 : 0, nav->navLogNoProgress());
    put(text, " goal=%.1f,%.1f,%.1f goalDist=%.1f goalXZ=%.1f goalPoly=%d startPoly=%d infPoly=%d infIsland=%d "
              "obstacles=%u",
        goal.x, goal.y, goal.z, nav->getTargetDistance(), horizontal(toGoalX, toGoalZ), nav->navLogGoalPolygon(),
        nav->navLogStartPolygon(), nav->navLogInfantryPolygon(), nav->navLogInfantryIsland(),
        static_cast<unsigned int>(nav->getObstacles().size()));
    // path progress and avoiding: the point walked to, what is left, and the room to each side
    put(text, " pathLen=%.1f noThrottle=%.1f angleDiff=%.2f space=%.2f|%.2f", nav->navLogPathLength(),
        nav->navLogNoThrottle(), nav->navLogAngleDiff(), nav->getSpaceLeft(), nav->getSpaceRight());
    Vec3 point = { 0.0f, 0.0f, 0.0f };
    if (nav->navLogCurrentPointPosition(point))
        put(text, " wp=%.1f,%.1f,%.1f wpDist=%.1f", point.x, point.y, point.z,
            horizontal(point.x - pos.x, point.z - pos.z));
    else
        text += " wp=none";

    // navigation mesh under the bot: the engine's last valid position, and where the closest valid polygon is
    IPIMobile* const mobile = self->getMobile();
    IPIUnit* const unit = self->getUnit();
    if (mobile)
    {
        const IPIMobile::ValidPos& valid = mobile->getLastValidPosition(mobile->getVehicleNumber());
        put(text, " lastValid=poly%u/island%u dist=%.1f", valid.polygon, valid.island,
            horizontal(valid.position.x - pos.x, valid.position.z - pos.z));
    }
    if (mobile && unit && IAIPathfinding::instance)
    {
        unsigned int island = 0, polygon = 0;
        Vec3 hit = { 0.0f, 0.0f, 0.0f };
        const bool found = IAIPathfinding::instance->findClosestValidPolygon(island, polygon, hit,
                                                                              mobile->getVehicleNumber(), pos, pos, 1,
                                                                              unit->getEquipmentType());
        if (found)
            put(text, " navmesh=poly%u/island%u off=%.1f", polygon, island, horizontal(hit.x - pos.x, hit.z - pos.z));
        else
            text += " navmesh=none";
    }

    // thinking: behaviour, plan, orders
    const int count = static_cast<int>(BotMain::getNBehaviours());
    const int held = bot->getMemory() ? bot->getMemory()->m_int0 : -1;
    BotScript* const plan = bot->getPlan();
    put(text, " behaviour=%d(%s) hasPlan=%d plan=%s default=%d lock=%d waypoints=%d planOkAge=%.1f", held,
        behaviourName(held), bot->hasPlan() ? 1 : 0, plan ? "yes" : "none", bot->hasDefaultPlan() ? 1 : 0,
        bot->getPlanLock() ? 1 : 0, bot->getWaypoints() ? 1 : 0, st.planOkTime < 0.0 ? -1.0 : t - st.planOkTime);
    if (plan)
    {
        const BAPStatement* const statement = static_cast<const BAPStatement*>(plan);
        put(text, " planId=%d pattern=%d", static_cast<int>(statement->getId()), statement->getPatternId());
    }
    put(text, " lastRequest=%s/%d(%s)/%s/initiated=%d/age=%.1f nulls=%u",
        st.planTime < 0.0 ? "-" : (st.planFromDecision ? "decision" : "default"), st.planBehaviour,
        behaviourName(st.planBehaviour), st.planGot ? "plan" : "NOPLAN", st.planInitiated ? 1 : 0,
        st.planTime < 0.0 ? -1.0 : t - st.planTime, st.planNulls);
    UrgencyGenerator** const generators = bot->getBehaviourUrgencyGenerators();
    text += " urgencies=";
    bool first = true;
    for (int i = 0; generators && i < count; ++i)
    {
        if (!generators[i])
            continue;
        put(text, "%s%d:%.2f", first ? "" : "|", i, generators[i]->getUrgency(bot));
        first = false;
    }
    if (first)
        text += "-";
    put(text, " eq=%d prevEq=%d eqAge=%.1f", st.eqType, st.prevEq, t - st.eqSince);
    put(text, " grenadeFlag=%d takingOrders=%d orders=", nav->getGrenadeFlag() ? 1 : 0, bot->isTakingOrders() ? 1 : 0);
    bool anyOrder = false;
    // BotMain::getCurrentOrders is never read: its pointer stays unset until the first order (spin log crash).
    for (int i = 0; i < count; ++i)
    {
        std::list<unsigned int>* const targets = bot->getOrderList(static_cast<unsigned char>(i));
        const unsigned int n = targets ? static_cast<unsigned int>(targets->size()) : 0u;
        if (!n)
            continue;
        put(text, "%s%d(%s):n%u", anyOrder ? "|" : "", i, behaviourName(i), n);
        anyOrder = true;
    }
    if (!anyOrder)
        text += "-";

    // inputs the engine will apply: stale values with no plan running are the suspect
    const io::PlayerInput* const input = bot->getInput();
    put(text, " in=throttle:%.2f|yaw:%.2f|pitch:%.2f|roll:%.2f|lookX:%.2f|lookY:%.2f|sprint:%.0f|altSprint:%.0f|fire:%.0f",
        mapped(input, io::PIThrottle), mapped(input, io::PIYaw), mapped(input, io::PIPitch), mapped(input, io::PIRoll),
        mapped(input, io::PIMouseLookX), mapped(input, io::PIMouseLookY), mapped(input, io::PISprint),
        mapped(input, io::PIAltSprint), mapped(input, io::PIFire));
    put(text, " enemiesSeen=%d firing=%d fireAllowed=%d override=%d", enemiesSeen, bot->isFiring() ? 1 : 0,
        bot->isFireAllowed() ? 1 : 0, agent->lookLogOverride() ? 1 : 0);
    return text;
}

} // anonymous namespace

void event(BotMain* bot, const char* tag, double minInterval)
{
    const OpenBF2AiNavLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    static std::map<std::pair<unsigned int, std::string>, double> last;
    const std::pair<unsigned int, std::string> key(bot->getBotId(), tag);
    const double t = now();
    const std::map<std::pair<unsigned int, std::string>, double>::const_iterator it = last.find(key);
    if (it != last.end() && t >= it->second && t - it->second < minInterval)
        return;
    last[key] = t;
    std::string text;
    putClock(text);
    put(text, "equipment=%u", bot->getCurrentEquipment());
    log->line(tag, bot->getPlayerId(), bot->getSide(), text.c_str());
}

void planGenerated(BotMain* bot, int behaviour, bool gotPlan, bool initiated, bool fromDecision)
{
    const OpenBF2AiNavLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    BotState& st = states()[bot->getBotId()];
    st.planTime = now();
    st.planBehaviour = behaviour;
    st.planGot = gotPlan;
    st.planInitiated = initiated;
    st.planFromDecision = fromDecision;
    if (!gotPlan)
        ++st.planNulls;
}

void update(BotMain* bot)
{
    const OpenBF2AiNavLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    const double t = now();
    const int side = bot->getSide();
    std::map<unsigned int, BotState>::iterator found = states().find(bot->getBotId());
    BotState& st = found == states().end() ? states()[bot->getBotId()] : found->second;

    // End an open episode when the bot is not a candidate any more, or was not seen for a while.
    const bool gap = st.lastSeen >= 0.0 && (t - st.lastSeen > kRespawnGap || t < st.lastSeen);
    Information* const self = bot->isDead() || bot->isDeactivated() || bot->getCurrentEquipment() == 0xFFFFFFFFu
                                  ? 0
                                  : informationManager->getInformation(bot->getCurrentEquipment());
    IAIPlayer* const player = bot->getPlayer();
    const char* why = 0;
    // The equipment type this bot has now: a vehicle seat while it rides, 3 for the soldier. A change is what a bot
    // that bailed out of a helicopter has just done.
    if (self && self->getUnit() && !gap)
    {
        const int eq = self->getUnit()->getEquipmentType();
        if (eq != st.eqType)
        {
            st.prevEq = st.eqType;
            st.eqType = eq;
            st.eqSince = t;
        }
    }
    if (gap)
        why = "gap";
    else if (!self || !player)
        why = "dead";
    else if (bot->getManDown())
        why = "down";
    else if (!self->isOfType(ITSoldier) || player->getDefaultVehicle() != player->getCurrentVehicle())
        why = "vehicle";
    else if (player->isParachuting())
        why = "parachute";
    else if (self->getPhysical() && self->getPhysical()->isInWater())
        why = "water";
    if (why)
    {
        if (st.kind != 0)
        {
            std::string text;
            putClock(text);
            put(text, "kind=%s duration=%.1f lines=%u why=%s from=%.1f,%.1f to=%.1f,%.1f maxAway=%.1f",
                st.kind == 1 ? "circle" : "still", (gap ? st.lastTrue : t) - st.since, st.lines, why, st.startX, st.startZ,
                st.lastX, st.lastZ, st.maxAway);
            log->line("navEnd", bot->getPlayerId(), side, text.c_str());
        }
        if (gap || !self || !player || bot->getManDown())
        {
            states().erase(bot->getBotId());
            return;
        }
        // still alive: keep the plan and equipment history, restart the movement window
        st.kind = 0;
        st.ring.clear();
        st.lastSeen = t;
        return;
    }
    st.lastSeen = t;
    if (t < st.nextStep)
        return;
    st.nextStep = t + kStep;

    const Vec3& pos = self->getPosition();
    Sample sample = { t, pos.x, pos.z };
    st.ring.push_back(sample);
    while (!st.ring.empty() && t - st.ring.front().time > kStillWindow + 1.0)
        st.ring.pop_front();

    float speed = 0.0f;
    if (self->getMobile())
    {
        const Vec3& v = self->getMobile()->getSpeed();
        speed = horizontal(v.x, v.z);
    }
    // net movement over the last 5 s and 10 s (0 while the ring does not span them)
    float net5 = -1.0f, net10 = -1.0f;
    for (std::deque<Sample>::const_iterator it = st.ring.begin(); it != st.ring.end(); ++it)
    {
        const double age = t - it->time;
        if (net5 < 0.0f && age <= kCircleWindow + 0.3 && age >= kCircleWindow - 0.3)
            net5 = horizontal(pos.x - it->x, pos.z - it->z);
        if (net10 < 0.0f && age <= kStillWindow + 0.6 && age >= kStillWindow - 0.6)
            net10 = horizontal(pos.x - it->x, pos.z - it->z);
    }
    BotNavigation* const nav = bot->getBotNavigation();
    int enemiesSeen = -1;
    bool circle = net5 >= 0.0f && speed > kMovingSpeed && !nav->isActive() && net5 < 0.5f * speed * kCircleWindow;
    bool still = false;
    if (!circle && net10 >= 0.0f && speed < kStillSpeed && net10 < 1.0f)
    {
        float parts[8][6];
        SensingAgent* const agent = bot->getSensingAgent();
        agent->lookLogBreakdown(parts, enemiesSeen);
        still = enemiesSeen > 0;
    }
    const int kind = circle ? 1 : (still ? 2 : 0);

    if (kind != 0)
    {
        st.lastTrue = t;
        if (st.kind != kind)
        {
            if (st.kind != 0)
            {
                std::string text;
                putClock(text);
                put(text, "kind=%s duration=%.1f lines=%u why=changed from=%.1f,%.1f to=%.1f,%.1f maxAway=%.1f",
                    st.kind == 1 ? "circle" : "still", t - st.since, st.lines, st.startX, st.startZ, st.lastX, st.lastZ,
                    st.maxAway);
                log->line("navEnd", bot->getPlayerId(), side, text.c_str());
            }
            st.kind = kind;
            st.since = t;
            st.lines = 0;
            st.lastLine = -100.0;
            st.startX = pos.x;
            st.startZ = pos.z;
            st.maxAway = 0.0f;
            st.planNulls = 0;
            if (enemiesSeen < 0)
            {
                float parts[8][6];
                bot->getSensingAgent()->lookLogBreakdown(parts, enemiesSeen);
            }
            std::string text;
            putClock(text);
            put(text, "kind=%s %s", kind == 1 ? "circle" : "still",
                snapshot(bot, self, st, t, speed, net5, net10, enemiesSeen).c_str());
            log->line("navStart", bot->getPlayerId(), side, text.c_str());
            ++st.lines;
            st.lastLine = t;
        }
        st.lastX = pos.x;
        st.lastZ = pos.z;
        const float away = horizontal(pos.x - st.startX, pos.z - st.startZ);
        if (away > st.maxAway)
            st.maxAway = away;
        if (t - st.lastLine >= kLineEvery)
        {
            if (enemiesSeen < 0)
            {
                float parts[8][6];
                bot->getSensingAgent()->lookLogBreakdown(parts, enemiesSeen);
            }
            std::string text;
            putClock(text);
            put(text, "kind=%s t=%.1f %s", kind == 1 ? "circle" : "still", t - st.since,
                snapshot(bot, self, st, t, speed, net5, net10, enemiesSeen).c_str());
            log->line("nav", bot->getPlayerId(), side, text.c_str());
            ++st.lines;
            st.lastLine = t;
        }
    }
    else if (st.kind != 0 && t - st.lastTrue >= kEndGrace)
    {
        std::string text;
        putClock(text);
        put(text, "kind=%s duration=%.1f lines=%u why=cleared speed=%.2f navActive=%d from=%.1f,%.1f to=%.1f,%.1f "
                  "maxAway=%.1f",
            st.kind == 1 ? "circle" : "still", st.lastTrue - st.since, st.lines, speed, nav->isActive() ? 1 : 0,
            st.startX, st.startZ, st.lastX, st.lastZ, st.maxAway);
        log->line("navEnd", bot->getPlayerId(), side, text.c_str());
        st.kind = 0;
    }

    if (bot->getPlan())
        st.planOkTime = t;

    if (t >= st.nextSample)
    {
        st.nextSample = t + kSampleEvery;
        if (kind == 0)
        {
            float parts[8][6];
            int seen = 0;
            bot->getSensingAgent()->lookLogBreakdown(parts, seen);
            std::string text;
            putClock(text);
            put(text, "kind=none %s", snapshot(bot, self, st, t, speed, net5, net10, seen).c_str());
            log->line("navSample", bot->getPlayerId(), side, text.c_str());
        }
    }
}

} // namespace navlog
} // namespace ai
} // namespace hfe
} // namespace dice
