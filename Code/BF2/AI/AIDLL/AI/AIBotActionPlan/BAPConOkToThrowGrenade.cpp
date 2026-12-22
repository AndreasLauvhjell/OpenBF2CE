// Package C (ai-w1-c-actions): recovered from libaidll.so 1.5.3153 (ia-32); ELF addresses on every body.

// static init: ELF 0x1E88E0 (__tcf_0 0x1E8940, _GLOBAL__I 0x1E8970): <iostream>'s Init object only.
#include <iostream>

#include "BAPConOkToThrowGrenade.h"
#include "BAPConOpenBF2GrenadeFriends.h"

#include "BAPActionInline.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SensedObject.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/OpenBF2AiGrenade.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFPhysics.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

namespace dice {
namespace hfe {
namespace ai {

namespace {

// [CHOSEN, not recovered] Personal mod: the switch-driven friendly check of the openbf2.sv.ai.bot.grenade*
// switches and its [AI grenade] logging (grenadeLog). Shared by BAPConOkToThrowGrenade (static attacks,
// path=static) and BAPConOpenBF2GrenadeFriends (grenadeCheckAllThrows, path=normal).
enum GrenadeBlockReason { kBlockRadius = 0, kBlockLead, kBlockMinRange, kBlockScore, kBlockTrace, kBlockReasonCount };
const char* const kGrenadeBlockReasonNames[kBlockReasonCount] = { "radius", "lead", "minRange", "score", "trace" };
const char* const kThrowPathNames[2] = { "static", "normal" };

/// Blocks per team (index = side 1/2) and reason since the last summary line, and aborts.
unsigned int g_grenadeBlocks[3][kBlockReasonCount];
unsigned int g_grenadeAborts[3];

/// A run of blocks of one bot: from its first block to the throw (delay) or to giving up (abort).
struct BlockEpisode
{
    double start;
    double last;
    int reason;
    int path;
    int side;
    int playerId;
};

std::map<unsigned int, BlockEpisode>& blockEpisodes()
{
    static std::map<unsigned int, BlockEpisode> episodes;
    return episodes;
}

/// A bot whose last block is more than this many seconds old has given the throw up.
const double kAbortGap = 3.0;

/// Counts an abort and writes its ev=abort line, at most one line per bot every 10 s game time.
void reportAbort(unsigned int botId, const BlockEpisode& e)
{
    if (e.side == 1 || e.side == 2)
        ++g_grenadeAborts[e.side];
    static std::map<unsigned int, double> lastLine;
    double& last = lastLine[botId];
    if (last != 0.0 && e.last - last < 10.0)
        return;
    last = e.last;
    std::fprintf(stderr, "[AI grenade] ev=abort t=%.1f team=%d p=%d bot=%u path=%s reason=%s blocked=%.1f\n", e.last,
                 e.side, e.playerId, botId, kThrowPathNames[e.path], kGrenadeBlockReasonNames[e.reason], e.last - e.start);
    std::fflush(stderr);
}

/// Writes one summary line per team at most once per 60 s game time, then clears the counters. Also
/// closes the block runs that have ended without a throw (ev=abort).
void reportGrenadeBlocks(double now)
{
    static double lastReport = 0.0;
    if (now - lastReport < 60.0)
        return;
    std::map<unsigned int, BlockEpisode>& episodes = blockEpisodes();
    for (std::map<unsigned int, BlockEpisode>::iterator it = episodes.begin(); it != episodes.end();) {
        if (now - it->second.last > kAbortGap) {
            reportAbort(it->first, it->second);
            episodes.erase(it++);
        } else {
            ++it;
        }
    }
    for (int team = 1; team <= 2; ++team) {
        const unsigned int* const n = g_grenadeBlocks[team];
        if (openbf2grenade::logEnabled(team)
            && (n[kBlockRadius] || n[kBlockLead] || n[kBlockMinRange] || n[kBlockScore] || n[kBlockTrace]
                || g_grenadeAborts[team])) {
            std::fprintf(stderr,
                         "[AI grenade] ev=blocks t=%.0f team=%d radius=%u lead=%u minRange=%u score=%u trace=%u aborts=%u\n",
                         now, team, n[kBlockRadius], n[kBlockLead], n[kBlockMinRange], n[kBlockScore], n[kBlockTrace],
                         g_grenadeAborts[team]);
        }
        for (int r = 0; r < kBlockReasonCount; ++r)
            g_grenadeBlocks[team][r] = 0;
        g_grenadeAborts[team] = 0;
    }
    std::fflush(stderr);
    lastReport = now;
}

/// Calls `visit(player, info)` for every player whose current vehicle is a soldier (information
/// looked up for `side`).
template <class Visit> void forEachSoldier(int side, Visit visit)
{
    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (unsigned int i = 0; i < players.size(); ++i) {
        IAIPlayer* const player = players[i];
        if (!player)
            continue;
        IAIObject* const vehicle = player->getCurrentVehicle();
        if (!vehicle)
            continue;
        Information* const info = bapinline::info(vehicle->getInformation(side));
        if (!info || !info->isOfType(ITSoldier))
            continue;
        visit(player, info);
    }
}

/// With grenadeLog 1 for the bot's side: counts a block the switches added, extends the bot's block
/// run and, at most once per bot every 2 s game time (the check runs every tick while the bot aims),
/// writes one ev=block line: the thrower's distance to the aim point and the friendly and enemy
/// soldiers within `radius` of it. On the static path a block the vanilla 7 m / 2.5 m check would
/// have made as well is neither counted nor logged.
void logGrenadeBlock(Bot* bot, GrenadeBlockReason reason, int path, const Vec3& aimPoint, const Vec3& throwerPosition,
                     float radius, double now)
{
    const int side = bot->getSide();
    if (!openbf2grenade::logEnabled(side))
        return;
    int friends = 0;
    int enemies = 0;
    bool vanillaBlocks = false;
    forEachSoldier(side, [&](IAIPlayer* player, Information* info) {
        const Vec3& p = info->getPosition();
        const float distSqr = bapinline::lengthSqr(bapinline::sub(aimPoint, p));
        if (player->getSide() == side) {
            if (std::fabs(p.y - aimPoint.y) < 2.5f && distSqr < 49.0f)
                vanillaBlocks = true;
            if (distSqr < radius * radius)
                ++friends;
        } else if (distSqr < radius * radius) {
            ++enemies;
        }
    });
    if (vanillaBlocks && path == openbf2grenade::kPathStatic)
        return;
    if (side == 1 || side == 2)
        ++g_grenadeBlocks[side][reason];

    const unsigned int botId = bot->getBotId();
    std::map<unsigned int, BlockEpisode>& episodes = blockEpisodes();
    std::map<unsigned int, BlockEpisode>::iterator run = episodes.find(botId);
    if (run != episodes.end() && now - run->second.last > kAbortGap) {
        reportAbort(botId, run->second);
        episodes.erase(run);
        run = episodes.end();
    }
    if (run == episodes.end()) {
        const BlockEpisode e = { now, now, reason, path, side, bot->getPlayerId() };
        episodes[botId] = e;
    } else {
        run->second.last = now;
        run->second.reason = reason;
        run->second.path = path;
    }

    static std::map<unsigned int, double> lastLine;
    double& last = lastLine[botId];
    if (last != 0.0 && now - last < 2.0)
        return;
    last = now;
    const float dist = std::sqrt(bapinline::lengthSqr(bapinline::sub(aimPoint, throwerPosition)));
    std::fprintf(stderr,
                 "[AI grenade] ev=block t=%.1f team=%d p=%d bot=%u path=%s reason=%s dist=%.1f radius=%.1f friends=%d "
                 "enemies=%d\n",
                 now, side, bot->getPlayerId(), botId, kThrowPathNames[path], kGrenadeBlockReasonNames[reason], dist,
                 radius, friends, enemies);
    std::fflush(stderr);
}

/// The switch-driven friendly and minimum-range check around `aimPoint`. Without the published
/// switches, or with their defaults 7 / 2.5 / 0 / 0, it is the shipped friendly check (PE 0x101B2750
/// and ELF 0x1E8050 both compare against 2.5 and 49.0). Returns false when the throw must wait.
bool friendliesClear(Bot* bot, Information* self, WeaponInfo* weapon, const Vec3& aimPoint, int path, double now,
                     bool friendCheck)
{
    const OpenBF2AiGrenadeSettings* const tk = openbf2grenade::settings();
    const int side = bot->getSide();
    // grenadeShiftAim: hold the throw while the last scoring found no point with at least +1.
    if (weapon->getIsThrown() && openbf2grenade::shiftAimEnabled(side)) {
        std::map<unsigned int, openbf2grenade::ShiftRecord>::const_iterator shift =
            openbf2grenade::shiftRecords().find(bot->getBotId());
        if (shift != openbf2grenade::shiftRecords().end() && now - shift->second.time < 1.0 && !shift->second.ok) {
            reportGrenadeBlocks(now);
            logGrenadeBlock(bot, kBlockScore, path, aimPoint, self->getPosition(),
                            tk->effective(OpenBF2AiGrenadeSettings::kFriendlyRadius, side), now);
            return false;
        }
    }
    if (!friendCheck)
        return true;
    float friendlyRadiusSqr = 49.0f;
    float friendlyHeight = 2.5f;
    float friendlyLead = 0.0f;
    float minRange = 0.0f;
    if (tk) {
        const float radius = tk->effective(OpenBF2AiGrenadeSettings::kFriendlyRadius, side);
        friendlyRadiusSqr = radius * radius;
        friendlyHeight = tk->effective(OpenBF2AiGrenadeSettings::kFriendlyHeight, side);
        friendlyLead = tk->effective(OpenBF2AiGrenadeSettings::kFriendlyLead, side);
        minRange = tk->effective(OpenBF2AiGrenadeSettings::kMinRange, side);
    }
    struct FriendlyNear {
        Vec3 aim;
        float radiusSqr;
        float height;
        bool operator()(const Vec3& p) const
        {
            if (!(std::fabs(p.y - aim.y) < height))
                return false;
            const Vec3 d = bapinline::sub(aim, p);
            return d.x * d.x + d.y * d.y + d.z * d.z < radiusSqr;
        }
    };
    const FriendlyNear friendlyNear = { aimPoint, friendlyRadiusSqr, friendlyHeight };

    if (tk)
        reportGrenadeBlocks(now);
    const float friendlyRadius = std::sqrt(friendlyRadiusSqr);
    const Vec3 throwerPosition = self->getPosition();

    const std::vector<IAIPlayer*>& players =
        static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)->getAllPlayers();
    for (unsigned int i = 0; i < players.size(); ++i) {
        IAIPlayer* player = players[i];
        if (!player || player->getSide() != side)
            continue;
        IAIObject* vehicle = player->getCurrentVehicle();
        if (!vehicle)
            continue;
        Information* info = bapinline::info(vehicle->getInformation(side));
        if (!info || !info->isOfType(ITSoldier))
            continue;
        const Vec3& position = info->getPosition();
        if (friendlyNear(position)) {
            if (tk)
                logGrenadeBlock(bot, kBlockRadius, path, aimPoint, throwerPosition, friendlyRadius, now);
            return false;
        }
        if (friendlyLead > 0.0f && info->getMobile()) {
            const Vec3& speed = info->getMobile()->getSpeed();
            const Vec3 ahead = bapinline::vec3(position.x + speed.x * friendlyLead, position.y + speed.y * friendlyLead,
                                               position.z + speed.z * friendlyLead);
            if (friendlyNear(ahead)) {
                logGrenadeBlock(bot, kBlockLead, path, aimPoint, throwerPosition, friendlyRadius, now);
                return false;
            }
        }
    }
    if (minRange > 0.0f && weapon->getIsThrown()) {
        const Vec3 d = bapinline::sub(aimPoint, throwerPosition);
        if (d.x * d.x + d.y * d.y + d.z * d.z < minRange * minRange) {
            logGrenadeBlock(bot, kBlockMinRange, path, aimPoint, throwerPosition, friendlyRadius, now);
            return false;
        }
    }
    return true;
}

/// After a passed check: with grenadeLog or grenadeWarnFriendlies on for the bot's side, remembers the
/// aim point (AICollisionHandler::handleProjectileFire reads it at the throw); with grenadeLog also the
/// throw context for the ev=detonate line, and closes the bot's block run (delay).
void recordGrenadeAim(Bot* bot, Information* self, unsigned int targetHandle, const Vec3& aimPoint, int path, double now)
{
    const int side = bot->getSide();
    const bool log = openbf2grenade::logEnabled(side);
    if (!log && !(openbf2grenade::warnRadius(side) > 0.0f))
        return;
    openbf2grenade::AimRecord record = { aimPoint, now, path, -1, 0.0f, -1, 0.0f, -1.0f, 0, 0.0f, -1.0f, 0, 0, 0 };
    if (log) {
        std::map<unsigned int, openbf2grenade::ShiftRecord>::const_iterator shift =
            openbf2grenade::shiftRecords().find(bot->getBotId());
        if (shift != openbf2grenade::shiftRecords().end() && now - shift->second.time < 1.0) {
            record.shift = shift->second.shift;
            record.score = shift->second.score;
            record.enemyHits = shift->second.enemyHits;
            record.friendHits = shift->second.friendHits;
        }
        const unsigned int botId = bot->getBotId();
        std::map<unsigned int, BlockEpisode>& episodes = blockEpisodes();
        std::map<unsigned int, BlockEpisode>::iterator run = episodes.find(botId);
        if (run != episodes.end()) {
            if (now - run->second.last <= kAbortGap)
                record.delay = static_cast<float>(now - run->second.start);
            else
                reportAbort(botId, run->second);
            episodes.erase(run);
        }
        const Vec3& from = self->getPosition();
        if (Information* const target = bapinline::info(targetHandle)) {
            record.targetPid = target->getPlayerId();
            record.targetDy = target->getPosition().y - from.y;
            if (target->getMobile())
                record.targetMove = target->getMobile()->getSpeedMagnitude();
        }
        if (SensedObject* const sensed = bot->getSensedObjectFromHandle(targetHandle)) {
            if (sensed->m_flags & SensedObject::SENSE_INDIRECT)
                record.seen = 1;
            else if (sensed->m_flags & SensedObject::SENSE_SEEN)
                record.seen = 0;
            else
                record.seen = 2;
        }
        const int playerId = bot->getPlayerId();
        forEachSoldier(side, [&](IAIPlayer* player, Information* info) {
            if (player->getSide() != side || player->getId() == playerId)
                return;
            const Vec3 offset = bapinline::sub(info->getPosition(), aimPoint);
            const float dist = std::sqrt(bapinline::lengthSqr(offset));
            if (record.friendMin < 0.0f || dist < record.friendMin)
                record.friendMin = dist;
            if (dist < 20.0f && dist > 0.0f && info->getMobile()) {
                const float closing = -bapinline::dot(info->getMobile()->getSpeed(), offset) / dist;
                if (closing > 1.0f)
                    ++record.friendClose;
            }
        });
    }
    openbf2grenade::lastAims()[bot->getBotId()] = record;
}

} // anonymous namespace

// ELF 0x1E7FF0 (C1; C2 0x1E7F90)
BAPConOkToThrowGrenade::BAPConOkToThrowGrenade(unsigned int object, BAPVariable<Vec3>* targetPoint,
                                               BAPVariable<Vec3>* throwDirection)
{
    m_object = object;
    m_targetPoint = targetPoint;
    m_throwDirection = throwDirection;
}

// ELF 0x1E8990 (D1; D0 0x1E89E0): the Aimer and the base only.
BAPConOkToThrowGrenade::~BAPConOkToThrowGrenade()
{
}

// ELF 0x1E8050 (PE 0x101B2750). A soldier waits 10 s after a failed static attack; no friendly soldier may stand
// within 7 m of the target point (|dy| < 2.5). The throw is traced from the projectile origin to
// the apex (Aimer::getTurnPointForGrenade, only while the bot simulates artillery; otherwise three
// units along the throw direction), ignoring the bot's object; without a hit on that leg, from the
// apex to the target point, ignoring the target's object (no hit there: ok). A hit 3.5 m or more
// from the target point fails and stamps the failed static (sky) attack time. The bot's
// information and weapon are not null-checked; without the target information: false.
// [CHOSEN, not recovered] The openbf2.sv.ai.bot.grenade* switches can widen the friendly check, add a
// projected friendly position and a minimum throw distance; their defaults keep the shipped checks.
bool BAPConOkToThrowGrenade::evaluate(Bot* bot)
{
    BotMain* main = static_cast<BotMain*>(bot);
    Information* self = bapinline::info(bot->getCurrentEquipment());
    IPIArmament* armament = self->getArmament();
    WeaponInfo* weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(armament->getActiveWeapon()));
    Information* target = bapinline::info(m_object);
    if (!target)
        return false;
    const double now = bapinline::gameTime();
    if (now - main->getTimeOfLastFailedStaticAttack() < 10.0 && self->isOfType(ITSoldier))
        return false;

    // [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.grenadeFriendlyRadius / Height / Lead and
    // grenadeMinRange (AIUtils/OpenBF2AiGrenade.h). With their defaults the check is the shipped one.
    const Vec3 aimPoint = m_targetPoint->m_value;
    if (!friendliesClear(bot, self, weapon, aimPoint, openbf2grenade::kPathStatic, now, true))
        return false;

    bot->getSensedObjectFromHandle(m_object);   // answer dropped (0x1E8340)
    const float drag = weapon->getDrag();
    m_aimer.m_drag = drag;
    m_aimer.m_inverseDrag = drag != 0.0f ? 1.0f / drag : 0.0f;
    m_aimer.m_speed = weapon->getExitVelocity();
    const float gravityModifier = weapon->getGravityModifier();
    m_aimer.m_gravity = static_cast<float>(
        static_cast<double>(static_cast<IAIPhysics*>(CommonSingletonServer::m_iaiPhysics)->getGravity()) * gravityModifier);
    const Mat4& origin = weapon->getProjectileOrigin();

    float apexTime = 0.0f;
    Vec3 apex = bapinline::vec3(0.0f, 0.0f, 0.0f);
    if (!main->getBotWantsToSimulateArtillery()
        || !m_aimer.getTurnPointForGrenade(m_throwDirection->m_value, apex, apexTime)) {
        const Vec3& d = m_throwDirection->m_value;
        apex = bapinline::vec3(d.x * 3.0f, d.y * 3.0f, d.z * 3.0f);
    } else {
        apex.y = static_cast<float>((static_cast<double>(weapon->getExitVelocity()) * m_throwDirection->m_value.y * apexTime
                                     + apex.y) * 0.5);
    }
    const Vec3 from = bapinline::vec3(origin.m[12], origin.m[13], origin.m[14]);
    apex = bapinline::vec3(origin.m[12] + apex.x, origin.m[13] + apex.y, origin.m[14] + apex.z);

    Vec3 hit = bapinline::vec3(0.0f, 0.0f, 0.0f);
    bool ok = true;
    if (bapinline::collideLineIgnoring(from, apex, self->getAIObject(), hit)) {
        ok = false;
    } else if (bapinline::collideLineIgnoring(apex, m_targetPoint->m_value, target->getAIObject(), hit)) {
        ok = false;
    }
    if (!ok) {
        const Vec3 miss = bapinline::sub(m_targetPoint->m_value, hit);
        if (12.25f <= miss.x * miss.x + miss.y * miss.y + miss.z * miss.z) {
            if (!main->getBotWantsToSimulateArtillery()) {
                main->setTimeOfLastFailedStaticAttack(now);
            } else {
                main->setTimeOfLastFailedStaticSkyAttack(now);
                main->setBotIsSimulatingArtillery(false);
            }
            return false;
        }
    }
    if (main->getBotWantsToSimulateArtillery() && !weapon->getIsThrown())
        main->setBotIsSimulatingArtillery(true);
    // [CHOSEN, not recovered] grenadeLog / grenadeWarnFriendlies: remember the aim point for the
    // throw-to-detonation line and the friendly warning (AICollisionHandler::handleProjectileFire).
    recordGrenadeAim(bot, self, m_object, aimPoint, openbf2grenade::kPathStatic, now);
    return true;
}

// ELF 0x1E88D0
BAPConditionType BAPConOkToThrowGrenade::getConditionType() const
{
    return BAPCTOkToThrowGrenade;   // 56
}

// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.grenadeCheckAllThrows (BAPConOpenBF2GrenadeFriends.h).
// The friendly part of the check above for the hand-grenade throws the shipped plan does not check. Before
// BAPWrapperAiming has written an aim point (still zero), the target's position stands in for it. With
// grenadeCheckAllThrows 0 it runs no friendly check: it only holds the throw for grenadeShiftAim (score below
// +1) and records the aim point for the log.
bool BAPConOpenBF2GrenadeFriends::evaluate(Bot* bot)
{
    Information* const self = bapinline::info(bot->getCurrentEquipment());
    if (!self || !self->getArmament())
        return true;
    IPIArmament* const armament = self->getArmament();
    WeaponInfo* const weapon =
        WeaponInfoManager::m_instance->getInformation(armament->getWeapon(armament->getActiveWeapon()));
    if (!weapon || !weapon->getIsThrown())
        return true;
    Vec3 aimPoint = m_aimPoint ? m_aimPoint->m_value : bapinline::vec3(0.0f, 0.0f, 0.0f);
    if (aimPoint.x == 0.0f && aimPoint.y == 0.0f && aimPoint.z == 0.0f) {
        Information* const target = bapinline::info(m_object);
        if (!target)
            return true;
        aimPoint = target->getPosition();
    }
    const double now = bapinline::gameTime();
    const bool friendCheck = openbf2grenade::checkAllThrows(bot->getSide());
    if ((friendCheck || openbf2grenade::shiftAimEnabled(bot->getSide()))
        && !friendliesClear(bot, self, weapon, aimPoint, openbf2grenade::kPathNormal, now, friendCheck))
        return false;
    // grenadeTraceAllThrows: the throw-path trace of BAPConOkToThrowGrenade::evaluate for the non-artillery
    // case (three units along the throw direction, then a straight line to the aim point ignoring the
    // target; a hit 3.5 m or more from the aim point fails). Unlike the static path it stamps no failed
    // static attack time: the throw only waits.
    if (openbf2grenade::traceAllThrows(bot->getSide()) && m_throwDirection) {
        const Mat4& origin = weapon->getProjectileOrigin();
        const Vec3& d = m_throwDirection->m_value;
        const Vec3 from = bapinline::vec3(origin.m[12], origin.m[13], origin.m[14]);
        const Vec3 apex = bapinline::vec3(from.x + d.x * 3.0f, from.y + d.y * 3.0f, from.z + d.z * 3.0f);
        Information* const target = bapinline::info(m_object);
        Vec3 hit = bapinline::vec3(0.0f, 0.0f, 0.0f);
        bool blocked = false;
        if (bapinline::collideLineIgnoring(from, apex, self->getAIObject(), hit)
            || bapinline::collideLineIgnoring(apex, aimPoint, target ? target->getAIObject() : 0, hit))
            blocked = 12.25f <= bapinline::lengthSqr(bapinline::sub(aimPoint, hit));
        if (blocked) {
            const OpenBF2AiGrenadeSettings* const tk = openbf2grenade::settings();
            reportGrenadeBlocks(now);
            logGrenadeBlock(bot, kBlockTrace, openbf2grenade::kPathNormal, aimPoint, self->getPosition(),
                            tk->effective(OpenBF2AiGrenadeSettings::kFriendlyRadius, bot->getSide()), now);
            return false;
        }
    }
    recordGrenadeAim(bot, self, m_object, aimPoint, openbf2grenade::kPathNormal, now);
    return true;
}

// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.grenadeShiftAim (AIUtils/OpenBF2AiGrenade.h),
// called by BAPWrapperAiming for hand grenades. Candidates: the vanilla aim point, three rings of eight
// points at 1/3, 2/3 and 3/3 of grenadeShiftMax around it, and every enemy soldier's projected position
// within grenadeShiftMax of it. Score = enemies within the lethal radius (blast radius - grenadeLethalMargin)
// minus friendly soldiers, the thrower included, within the blast radius + grenadeFriendlyMargin, enemies at their position
// grenadeShiftLead seconds ahead and friendlies at both their current and projected positions. Ties go to
// the larger summed (1 - d / radius) margin, then to the smaller shift. Positions are the true soldier
// positions (as the vanilla friendly check uses), not the bot's sensed ones. A candidate's height follows
// the terrain difference from the vanilla point.
Vec3 openbf2grenade::shiftGrenadeAim(Bot* bot, Information* self, WeaponInfo* weapon, const Vec3& point)
{
    const OpenBF2AiGrenadeSettings* const s = settings();
    const int side = bot->getSide();
    const float shiftMax = s->effective(OpenBF2AiGrenadeSettings::kShiftMax, side);
    float radius = s->effective(OpenBF2AiGrenadeSettings::kShiftRadius, side);
    if (!(radius > 0.0f))
        radius = weapon->getExplosionRadius();
    float lethal = radius - s->effective(OpenBF2AiGrenadeSettings::kShiftLethalMargin, side);
    if (lethal < 0.5f)
        lethal = 0.5f;
    const float lead = s->effective(OpenBF2AiGrenadeSettings::kShiftLead, side);
    float friendRadius = radius + s->effective(OpenBF2AiGrenadeSettings::kFriendlyMargin, side);
    if (friendRadius < radius)
        friendRadius = radius;
    const float minRange = s->effective(OpenBF2AiGrenadeSettings::kMinRange, side);
    const float reach = (shiftMax > 0.0f ? shiftMax : 0.0f) + friendRadius;

    // Soldiers that can matter: within shiftMax + radius of the vanilla point (horizontal).
    std::vector<Vec3> enemies;
    std::vector<Vec3> friends;
    forEachSoldier(side, [&](IAIPlayer* player, Information* info) {
        const Vec3& p = info->getPosition();
        Vec3 ahead = p;
        if (lead > 0.0f && info->getMobile()) {
            const Vec3& v = info->getMobile()->getSpeed();
            ahead = bapinline::vec3(p.x + v.x * lead, p.y + v.y * lead, p.z + v.z * lead);
        }
        const float dx = ahead.x - point.x;
        const float dz = ahead.z - point.z;
        const float px = p.x - point.x;
        const float pz = p.z - point.z;
        if (dx * dx + dz * dz > reach * reach && px * px + pz * pz > reach * reach)
            return;
        if (player->getSide() == side) {
            friends.push_back(p);
            if (lead > 0.0f)
                friends.push_back(ahead);
        } else {
            enemies.push_back(ahead);
        }
    });

    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    const float groundAtPoint = terrain ? terrain->getHeight(point.x, point.z) : point.y;
    std::vector<Vec3> candidates;
    candidates.push_back(point);
    if (shiftMax > 0.0f) {
        for (int ring = 1; ring <= 3; ++ring) {
            const float r = shiftMax * static_cast<float>(ring) / 3.0f;
            for (int k = 0; k < 8; ++k) {
                const float a = static_cast<float>(k) * 0.785398163f;
                candidates.push_back(bapinline::vec3(point.x + r * std::cos(a), point.y, point.z + r * std::sin(a)));
            }
        }
        for (unsigned int i = 0; i < enemies.size(); ++i) {
            const float dx = enemies[i].x - point.x;
            const float dz = enemies[i].z - point.z;
            if (dx * dx + dz * dz <= shiftMax * shiftMax)
                candidates.push_back(bapinline::vec3(enemies[i].x, point.y, enemies[i].z));
        }
    }

    const Vec3 from = self->getPosition();
    bool found = false;
    Vec3 best = point;
    int bestScore = 0;
    int bestEnemies = 0;
    int bestFriends = 0;
    float bestMargin = 0.0f;
    float bestShift = 0.0f;
    for (unsigned int c = 0; c < candidates.size(); ++c) {
        Vec3 q = candidates[c];
        if (c != 0 && terrain)
            q.y = point.y + terrain->getHeight(q.x, q.z) - groundAtPoint;
        if (c != 0 && minRange > 0.0f && bapinline::lengthSqr(bapinline::sub(q, from)) < minRange * minRange)
            continue;
        int enemyHits = 0;
        int friendHits = 0;
        float margin = 0.0f;
        for (unsigned int i = 0; i < enemies.size(); ++i) {
            const float d = std::sqrt(bapinline::lengthSqr(bapinline::sub(enemies[i], q)));
            if (d < lethal)
                ++enemyHits;
            if (d < radius)
                margin += 1.0f - d / radius;
        }
        // A friendly counts once even when both of its positions are inside (pairs with lead > 0).
        const unsigned int step = lead > 0.0f ? 2u : 1u;
        for (unsigned int i = 0; i < friends.size(); i += step) {
            float d = std::sqrt(bapinline::lengthSqr(bapinline::sub(friends[i], q)));
            if (step == 2u) {
                const float d2 = std::sqrt(bapinline::lengthSqr(bapinline::sub(friends[i + 1], q)));
                if (d2 < d)
                    d = d2;
            }
            if (d < friendRadius) {
                ++friendHits;
                margin -= 1.0f - d / friendRadius;
            }
        }
        const int score = enemyHits - friendHits;
        const float shift = std::sqrt((q.x - point.x) * (q.x - point.x) + (q.z - point.z) * (q.z - point.z));
        if (!found || score > bestScore || (score == bestScore && margin > bestMargin + 0.001f)
            || (score == bestScore && std::fabs(margin - bestMargin) <= 0.001f && shift < bestShift)) {
            found = true;
            best = q;
            bestScore = score;
            bestEnemies = enemyHits;
            bestFriends = friendHits;
            bestMargin = margin;
            bestShift = shift;
        }
    }

    const ShiftRecord record = { bapinline::gameTime(), bestScore >= 1, bestShift, bestScore, bestEnemies, bestFriends };
    shiftRecords()[bot->getBotId()] = record;
    return bestScore >= 1 ? best : point;
}

} // namespace ai
} // namespace hfe
} // namespace dice
