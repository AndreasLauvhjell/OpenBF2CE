// [CHOSEN, not recovered] Personal mod: water rescue for soldier bots.
//
// Why: retail's only water rescue (BotManager::actionExecutePlan) respawns a bot whose path search is
// pending while it is in water and NOT in air. For a soldier "in air" is the inverse of the on-ground
// flag (AIObjectPhysical::isInAir, bf2 ia32 0x841A0C0), and a swimmer has no ground contact, so the
// rescue never fires for swimmers. Squad orders keep the same path (SquadMember re-paths only
// without m_havePath), so a bot that swims at a bank it cannot climb keeps trying forever.
//
// What: per bot, while it swims, every openbf2.sv.ai.waterEscapeStuckTime seconds without 6 m of net
// progress counts as one stuck interval, and so does swimming back and forth (under 0.75 m/s of net
// progress from the entry point after two intervals).
//   waterEscape 1: search 16 directions, waterEscapeSearchMin..Max metres out, for the closest soldier
//     navmesh point in standing depth on the terrain (see findLanding: shallow water, not a pier
//     deck), skip directions already tried, and send the bot there with a one-goal WPMoveTo (the
//     waypoint form SquadMember uses), sprinting (the faster crawl stroke). Landings behind a shore steeper than 30 degrees are skipped.
//     Nothing found in that ring: a second pass at twice the distance accepting up to 1.0 m depth.
//     Nothing found: the next attempt tries the remaining directions. After waterEscapeAttempts attempts the bot respawns (retail's own remedy).
//     On leaving the water the squad is asked to re-path (SquadMember::setForcePathUpdate).
//   waterEscape 0: nothing is changed; only the measurements are logged (A/B baseline).
// Settings: AI/AIInterface/OpenBF2AiWater.h (published by the server; defaults until then). Rescue on by default.
// [TEMP] log openbf2.sv.ai.bot.waterLog: "[EV water] ... ev=enter|stuck|escape|no-landing|respawn|exit|abort
// ...". exit carries the time in water, the attempts and the mode, which is the data to compare;
// abort = the water episode ended without the bot getting out (died, downed, seated, not visited).
// [RETIRE-WHEN for the log: bot-water-verified]

#ifndef AI_AIDLL_AI_MAIN_WATERESCAPE_H
#define AI_AIDLL_AI_MAIN_WATERESCAPE_H

#include <cmath>
#include <ctime>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "IAIPathfinding.h"
#include "CommonSingletonServer.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SquadMember.h"
#include "../AIBot/WPMoveTo.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/OpenBF2AiWater.h"
#include "../../../../Core/ClassManager.h"

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {
namespace waterescape {

/// The server's settings block, or the defaults while there is none.
inline const OpenBF2AiWater& settings()
{
    static const OpenBF2AiWater defaults = openBf2AiWaterDefaults();
    static const OpenBF2AiWater* cached = 0;
    static unsigned int misses = 0;
    if (!cached && classManager && (misses++ & 63u) == 0)
        cached = static_cast<const OpenBF2AiWater*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiWaterName)));
    return cached ? *cached : defaults;
}

struct State
{
    bool   inWater;
    double since;          // entered the water
    double intervalStart;  // start of the current stuck interval
    Vec3   intervalPos;    // position at intervalStart
    Vec3   entryPos;       // position when it entered the water
    int    attempts;
    bool   escaping;       // an escape waypoint was given
    std::vector<float> triedAngles;
    double lastSeen;       // last visit while in water
};

inline std::map<unsigned int, State>& states()
{
    static std::map<unsigned int, State> s;
    return s;
}

inline void log(const char* event, Bot* bot, const State& s, double now, const std::string& extra)
{
    const OpenBF2AiWater& set = settings();
    if (!set.log || !set.line)
        return;
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(1);
    const std::time_t seconds = std::time(0);
    if (const std::tm* const local = std::localtime(&seconds))
    {
        char clock[16] = "";
        std::strftime(clock, sizeof(clock), "%H:%M:%S", local);
        out << "clock=" << clock << " ";
    }
    out << "ev=" << event << " inWater=" << (now - s.since) << "s attempts=" << s.attempts
        << " mode=" << (set.escape ? "rescue" : "measure");
    if (!extra.empty())
        out << " " << extra;
    set.line("water", bot->getPlayerId(), bot->getSide(), out.str().c_str());
}

inline bool angleTried(const State& s, float angle)
{
    for (size_t i = 0; i < s.triedAngles.size(); ++i)
    {
        float d = std::fabs(angle - s.triedAngles[i]);
        if (d > 3.14159265f)
            d = 6.28318531f - d;
        if (d < 0.52f)   // 30 degrees
            return true;
    }
    return false;
}

// Best landing point around `from`, or false. `scale` widens the ring on later attempts.
// A landing is a navmesh point in standing depth: the terrain there lies at most kMaxStandDepth below
// the water surface (a pier deck over deep water fails this, its terrain is deep). The infantry navmesh only reaches into water that shallow (vanilla
// AIPathfinding.ai: aiPathfinding.maxWaterDepth 0.7) and only covers ground a soldier can walk
// (maxSlope 30), so from such a point there is walkable ground up the shore; no guess about the height
// of a bank is needed. Steep banks and quay walls have no shallow navmesh and are never chosen.
const float kMaxStandDepth = 0.7f;     // vanilla AIPathfinding.ai maxWaterDepth
const float kDryTolerance = 0.3f;      // the navmesh edge may sit a little above the water line
const float kMaxShoreSlope = 0.5235988f;   // 30 degrees: vanilla AIPathfinding.ai Infantry maxSlope 30
// Second pass when the first finds nothing (2026-11-17 round: 101 of 113 searches found nothing):
// twice the distance and up to 1.0 m standing depth (chest deep, still wadeable).
const float kWideScale = 2.0f;
const float kWideStandDepth = 1.0f;
const float kStep = 2.0f;              // probe spacing along each search direction

// Why each direction was rejected; logged with no-landing so the filters can be tuned from data.
struct Rejects
{
    int tried, noPolygon, tooDeep, dry, steep;
};

struct Landing
{
    Vec3  goal;
    float angle;
    float depth;     // water level - terrain height at the goal
    float slope;     // terrain slope at the goal, degrees
};

inline bool findLanding(Information* self, const Vec3& from, State& s, float scale, float maxDepth, Landing& best,
                        Rejects& r)
{
    IPIMobile* const mobile = self->getMobile();
    IPIUnit* const unit = self->getUnit();
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    if (!mobile || !unit || !IAIPathfinding::instance || !terrain)
        return false;
    const int vehicle = mobile->getVehicleNumber();
    const int equipment = unit->getEquipmentType();
    const float rMin = settings().searchMin;          // minimum horizontal distance
    const float rMax = settings().searchMax * scale;
    bool found = false;
    float bestDistance = 0.0f;
    for (int i = 0; i < 16; ++i)
    {
        const float angle = static_cast<float>(i) * 0.39269908f;   // 22.5 degrees
        if (angleTried(s, angle))
            continue;
        ++r.tried;
        const float dx = std::sin(angle);
        const float dz = std::cos(angle);
        // Walk the direction in kStep steps from rMin to rMax and take the first point that is on the
        // navmesh and shallow enough to stand in. (findClosestValidPolygon over the whole segment
        // returns its first navmesh sample, which in a river is usually deep water: the 2026-11-18
        // run 6 found landings only 5 m out, and 20 searches refused all 16 directions as deep.)
        // Each probe is a one-sample findClosestValidPolygon; its point keeps the line's height (the
        // bot's own, MapContainer::findClosestValidPolygon ELF 0x3A1C60), so the goal is put on the
        // terrain and a deck over deep water is refused by the depth test.
        bool sawPolygon = false, sawDeep = false, sawDry = false, sawSteep = false, accepted = false;
        Vec3 candidate = { 0.0f, 0.0f, 0.0f };
        float depth = 0.0f;
        float horizontal = 0.0f;
        for (float d = rMin; d <= rMax && !accepted && !sawSteep; d += kStep)
        {
            const Vec3 probe = { from.x + dx * d, from.y, from.z + dz * d };
            unsigned int island = 0;
            unsigned int polygon = 0;
            Vec3 hit = { 0.0f, 0.0f, 0.0f };
            if (!IAIPathfinding::instance->findClosestValidPolygon(island, polygon, hit, vehicle, probe, probe, 1,
                                                                   equipment))
                continue;
            sawPolygon = true;
            const float ground = terrain->getHeight(hit.x, hit.z);
            const float here = terrain->getWaterLevel(hit.x, hit.z) - ground;
            if (here > maxDepth)
            {
                sawDeep = true;
                continue;
            }
            if (here < -kDryTolerance)
            {
                sawDry = true;                          // dry ground without a shallow approach
                continue;
            }
            // The shore on the way must be walkable: along the line from the bot to this point, every
            // sample whose ground lies within the standing band (water level - kMaxStandDepth .. + 1 m)
            // must have a terrain slope within kMaxShoreSlope. Terrain only: piers and walls are
            // objects. A steep shore here also blocks every farther point in this direction.
            const float hx = hit.x - from.x;
            const float hz = hit.z - from.z;
            const float dist = std::sqrt(hx * hx + hz * hz);
            bool steep = terrain->getSlope(hit.x, hit.z) > kMaxShoreSlope;
            const int steps = static_cast<int>(dist);
            for (int k = 1; k <= steps && !steep; ++k)
            {
                const float f = static_cast<float>(k) / dist;
                const float sx = from.x + hx * f;
                const float sz = from.z + hz * f;
                const float g = terrain->getHeight(sx, sz);
                const float w = terrain->getWaterLevel(sx, sz);
                if (g >= w - kMaxStandDepth && g <= w + 1.0f && terrain->getSlope(sx, sz) > kMaxShoreSlope)
                    steep = true;
            }
            if (steep)
            {
                sawSteep = true;
                continue;
            }
            candidate = hit;
            candidate.y = ground;
            depth = here;
            horizontal = dist;
            accepted = true;
        }
        if (!accepted)
        {
            if (!sawPolygon)
                ++r.noPolygon;
            else if (sawSteep)
                ++r.steep;
            else if (sawDeep)
                ++r.tooDeep;
            else if (sawDry)
                ++r.dry;
            continue;
        }
        if (!found || horizontal < bestDistance)
        {
            found = true;
            bestDistance = horizontal;
            best.goal = candidate;
            best.angle = angle;
            best.depth = depth;
            best.slope = terrain->getSlope(candidate.x, candidate.z) * 57.29578f;
        }
    }
    return found;
}
// True while the bot swims toward a landing point this rescue chose. The caller then holds the
// sprint input, which in water is the faster crawl stroke (Soldier.cpp: swimming + sprinting uses
// speed row 6, phy-soldier-swimcrawl-speed 3.645 instead of swim 2.1), visible in game.
inline bool isEscaping(unsigned int botId)
{
    std::map<unsigned int, State>::const_iterator it = states().find(botId);
    return it != states().end() && it->second.inWater && it->second.escaping;
}

// Called for each bot BotManager::actionExecutePlan visits. True when the bot was respawned (the
// caller then skips it like retail's own respawn branch).
inline bool update(Bot* bot, Information* self, double now)
{
    const OpenBF2AiWater& set = settings();
    std::map<unsigned int, State>& all = states();
    if (!set.escape && !set.log)
    {
        all.clear();
        return false;
    }
    std::map<unsigned int, State>::iterator known = all.find(bot->getBotId());
    // A downed or seated bot, or one that was not visited for a while (dead bots are skipped by the
    // caller), ends its water episode without having got out.
    if (known != all.end() && known->second.inWater
        && (bot->getManDown() || !self || !self->isOfType(ITSoldier) || now - known->second.lastSeen > 5.0
            || now < known->second.since))
    {
        log("abort", bot, known->second, known->second.lastSeen, bot->getManDown() ? "why=down" : "why=gone");
        all.erase(known);
    }
    if (bot->getManDown() || !self || !self->isOfType(ITSoldier) || !bot->getPlayer())
        return false;
    IPIPhysical* const physical = self->getPhysical();
    const bool inWater = physical && physical->isInWater();
    State& s = all[bot->getBotId()];
    const Vec3 position = self->getPosition();

    if (!inWater)
    {
        if (s.inWater)
        {
            std::ostringstream extra;
            extra.setf(std::ios::fixed);
            extra.precision(1);
            const float ex = position.x - s.entryPos.x;
            const float ez = position.z - s.entryPos.z;
            extra << "how=" << (s.escaping ? "after-escape" : "own") << " fromEntry=" << std::sqrt(ex * ex + ez * ez)
                  << "m pos=" << position.x << "/" << position.y << "/" << position.z;
            log("exit", bot, s, now, extra.str());
            if (s.escaping && bot->getSquadMember())
                bot->getSquadMember()->setForcePathUpdate(true);
        }
        s = State();
        return false;
    }
    s.lastSeen = now;

    if (!s.inWater || now < s.since)
    {
        s = State();
        s.inWater = true;
        s.since = now;
        s.intervalStart = now;
        s.intervalPos = position;
        s.entryPos = position;
        s.lastSeen = now;
        std::ostringstream at;
        at.setf(std::ios::fixed);
        at.precision(1);
        at << "pos=" << position.x << "/" << position.y << "/" << position.z;
        log("enter", bot, s, now, at.str());
        return false;
    }

    if (now - s.intervalStart < set.stuckSeconds)
        return false;
    const float mx = position.x - s.intervalPos.x;
    const float mz = position.z - s.intervalPos.z;
    const float moved = std::sqrt(mx * mx + mz * mz);
    s.intervalStart = now;
    s.intervalPos = position;
    // Back-and-forth swimming covers more than 6 m per interval without getting anywhere: after two
    // intervals in the water, less than 0.75 m/s of net progress from the entry point (a straight swim
    // makes about 2.1 m/s, phy-soldier-swim-speed) also counts as stuck. A bot already swimming to a
    // chosen landing is left alone while it moves.
    const float ex = position.x - s.entryPos.x;
    const float ez = position.z - s.entryPos.z;
    const double inWaterFor = now - s.since;
    const bool wandering = inWaterFor >= 2.0 * set.stuckSeconds
                           && std::sqrt(ex * ex + ez * ez) < 0.75 * inWaterFor;
    if (moved >= 6.0f && (s.escaping || !wandering))
        return false;   // still making progress

    std::ostringstream where;
    where.setf(std::ios::fixed);
    where.precision(1);
    where << "moved=" << moved << "m wandering=" << (wandering ? 1 : 0) << " pos=" << position.x << "/" << position.y << "/" << position.z;
    log("stuck", bot, s, now, where.str());
    if (!set.escape)
        return false;

    ++s.attempts;
    if (s.attempts > set.attempts)
    {
        log("respawn", bot, s, now, std::string());
        static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->respawnBot(bot->getPlayer());
        s = State();
        return true;
    }

    Landing landing = {};
    Rejects nearPass = {};
    Rejects widePass = {};
    bool widened = false;
    if (!findLanding(self, position, s, 1.0f, kMaxStandDepth, landing, nearPass))
    {
        widened = true;
        if (!findLanding(self, position, s, kWideScale, kWideStandDepth, landing, widePass))
        {
            std::ostringstream why;
            const Rejects* passes[2] = { &nearPass, &widePass };
            for (int p = 0; p < 2; ++p)
            {
                const Rejects& r = *passes[p];
                why << (p ? " wide:" : "near:") << " tried=" << r.tried << " noPoly=" << r.noPolygon
                    << " deep=" << r.tooDeep << " dry=" << r.dry << " steep=" << r.steep;
            }
            log("no-landing", bot, s, now, why.str());
            return false;
        }
    }
    s.triedAngles.push_back(landing.angle);
    s.escaping = true;
    WPMoveTo::GoalList goals;
    goals.push_back(std::make_pair(landing.goal, -1));
    bot->setWaypoints(new WPMoveTo(0.0f, 60.0f, 2, goals));
    std::ostringstream extra;
    extra.setf(std::ios::fixed);
    extra.precision(1);
    const float gx = landing.goal.x - position.x;
    const float gz = landing.goal.z - position.z;
    extra << "goal=" << landing.goal.x << "/" << landing.goal.y << "/" << landing.goal.z
          << " dist=" << std::sqrt(gx * gx + gz * gz) << "m depth=" << landing.depth
          << "m slope=" << landing.slope << "deg heading=" << (landing.angle * 57.29578f)
          << " pass=" << (widened ? "wide" : "near");
    log("escape", bot, s, now, extra.str());
    return false;
}

} // namespace waterescape
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_WATERESCAPE_H
