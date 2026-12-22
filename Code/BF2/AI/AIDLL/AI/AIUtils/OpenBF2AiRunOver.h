// [CHOSEN, not recovered] Personal mod: AIDLL access to the openbf2.sv.ai.bot.* run-over switches
// (AIInterface/OpenBF2AiRunOverSettings.h), the horn record a honked bot dodges with, and the
// rate-limited [AI runover] summary line. Header only, so no new AIDLL translation unit.

#ifndef AI_AIDLL_AI_AIUTILS_OPENBF2AIRUNOVER_H
#define AI_AIDLL_AI_AIUTILS_OPENBF2AIRUNOVER_H

#include "../../../AIInterface/OpenBF2AiRunOverSettings.h"
#include "../../../../Core/ClassManager.h"

// The AI event log sink exists only in builds that carry the [EV] log (AI test build). Without it the
// [AI runover] t= falls back to the game clock.
#if defined(__has_include)
#if __has_include("../../../AIInterface/OpenBF2AiEventSink.h")
#include "../../../AIInterface/OpenBF2AiEventSink.h"
#define OPENBF2_RUNOVER_EVENT_SINK 1
#endif
#endif

#include <cmath>
#include <cstdio>
#include <map>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {
namespace openbf2runover {

/// The published run-over settings block, or null while no run-over switch has been set (vanilla).
/// A miss is retried only every 1024 calls, because the callers run every tick for every bot.
inline const OpenBF2AiRunOverSettings* settings()
{
    static const OpenBF2AiRunOverSettings* cached = 0;
    static unsigned int misses = 0;
    if (!cached && classManager && (misses++ & 1023u) == 0)
        cached = static_cast<const OpenBF2AiRunOverSettings*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiRunOverSettingsName)));
    return cached;
}

/// The switch value for the side, or `vanillaValue` while the switches are not published.
inline float value(int kind, int side, float vanillaValue)
{
    const OpenBF2AiRunOverSettings* const s = settings();
    return s ? s->effective(kind, side) : vanillaValue;
}

/// The [AI runover] log level (runOverLog): 0 none, 1 summary and contact lines, 2 also event lines.
/// 0 while the switches are not published.
inline int logLevel()
{
    const OpenBF2AiRunOverSettings* const s = settings();
    return s ? static_cast<int>(s->effective(OpenBF2AiRunOverSettings::kRunOverLog, 0)) : 0;
}

/// The [EV] clock: seconds since the round started (the [EV] log's t=) when the event sink is
/// published, else `gameTime`.
inline double evTime(double gameTime)
{
#if defined(OPENBF2_RUNOVER_EVENT_SINK)
    static IOpenBF2AiEventSink* sink = 0;
    static unsigned int misses = 0;
    if (!sink && classManager && (misses++ & 1023u) == 0)
        sink = static_cast<IOpenBF2AiEventSink*>(classManager->getSimpleSingleton(std::string(kOpenBF2AiEventSinkName)));
    if (sink)
        return sink->roundTime();
#endif
    return gameTime;
}

/// The last horn a bot received: the honking bot's current equipment and the game time.
struct HornRecord
{
    unsigned int equipment;
    double time;
};

const unsigned int kMaxHornRecords = 256;

inline HornRecord* hornRecord(unsigned int botId)
{
    static HornRecord records[kMaxHornRecords];
    static bool initialised = false;
    if (!initialised)
    {
        for (unsigned int i = 0; i < kMaxHornRecords; ++i)
        {
            records[i].equipment = 0xFFFFFFFFu;
            records[i].time = -1.0e9;
        }
        initialised = true;
    }
    return botId < kMaxHornRecords ? &records[botId] : 0;
}

/// Counters for the [AI runover] summary, per side (index 1 and 2; 0 collects any other side). Only
/// switch-added effects are counted, except `contacts`, which also counts with every effect off.
struct Stats
{
    unsigned int brakeLimited[3];   // vehicle ticks whose speed limit came from a friendly soldier
    unsigned int brakeStopped[3];   // ... with that limit at 0
    unsigned int brakeHorns[3];     // horns given by the soldier brake below vanilla's 2 m/s check
    unsigned int hornDodges[3];     // a honked bot sidestepped the honking vehicle
    unsigned int drivenTargets[3];  // an occupied enter/repair target was kept as a threat
    unsigned int gateBypass[3];     // a predicted collision that vanilla's speed gates would have dropped
    unsigned int steerSoldier[3];   // checkCollisions chose a friendly soldier as the obstacle
    unsigned int insideDodges[3];   // a soldier inside a vehicle's radius sidestepped it
    unsigned int hullBoxPredicts[3]; // a collision only the hull box predicted (avoidHullBox)
    unsigned int keepClears[3];     // a soldier stepped away from a friendly vehicle's side (avoidKeepClear)
    unsigned int sweepStops[3];     // vehicle ticks stopped by vehicleSoldierSweep
    unsigned int stuckAfterBrake[3]; // a vehicle was found stuck within 20 s of a soldier brake
    unsigned int contacts[3];       // ev=contact lines (a friendly soldier within 0.5 m of a moving hull)
    double steerSec[3];             // driving-bot seconds with a friendly soldier as the collided object
    double brakeSec[3];             // driving-bot seconds held by the soldier brake
    double stopSec[3];              // ... with the limit at 0
    double lastReport;
};

inline unsigned int sideIndex(int side)
{
    return (side == 1 || side == 2) ? static_cast<unsigned int>(side) : 0u;
}

inline void clearStats(Stats& s, unsigned int i)
{
    s.brakeLimited[i] = s.brakeStopped[i] = s.brakeHorns[i] = s.hornDodges[i] = s.drivenTargets[i]
        = s.gateBypass[i] = s.steerSoldier[i] = s.insideDodges[i] = s.stuckAfterBrake[i] = s.contacts[i]
        = s.hullBoxPredicts[i] = s.keepClears[i] = s.sweepStops[i] = 0;
    s.brakeSec[i] = s.stopSec[i] = s.steerSec[i] = 0.0;
}

inline Stats& stats()
{
    static Stats s;
    static bool initialised = false;
    if (!initialised)
    {
        for (unsigned int i = 0; i < 3; ++i)
            clearStats(s, i);
        s.lastReport = 0.0;
        initialised = true;
    }
    return s;
}

/// Per vehicle template counters for the ev=vstats summary lines, per side index (sideIndex). Only
/// bot-driven vehicles (CommonControls) are counted.
struct TemplateStats
{
    double driveSec;          // seconds a bot drove this template (checkSlowDown calls)
    double brakeSec;          // ... held by the soldier brake
    double stopSec;           // ... with the limit at 0
    double steerSec;          // ... with a friendly soldier as the collided (steering) object
    unsigned int contacts;    // ev=contact lines
    unsigned int steerSoldier; // checkCollisions chose a friendly soldier
    TemplateStats() : driveSec(0.0), brakeSec(0.0), stopSec(0.0), steerSec(0.0), contacts(0), steerSoldier(0) {}
};

inline std::map<std::string, TemplateStats>& templateStats(unsigned int team)
{
    static std::map<std::string, TemplateStats> perTeam[3];
    return perTeam[team < 3 ? team : 0];
}

/// Writes one summary line per side with counts at most once per 60 s of game time while the
/// switches are published and runOverLog is at least 1.
inline void report(double now)
{
    Stats& s = stats();
    if (!settings() || now - s.lastReport < 60.0)
        return;
    const bool write = logLevel() >= 1;
    for (unsigned int i = 0; i < 3; ++i)
    {
        if (write
            && (s.brakeLimited[i] || s.hornDodges[i] || s.drivenTargets[i] || s.gateBypass[i] || s.brakeHorns[i]
                || s.steerSoldier[i] || s.insideDodges[i] || s.stuckAfterBrake[i] || s.contacts[i] || s.steerSec[i] > 0.0 || s.hullBoxPredicts[i]
                || s.keepClears[i] || s.sweepStops[i]))
        {
            std::fprintf(stderr,
                         "[AI runover] ev=stats t=%.1f gt=%.0f team=%u brakeLimited=%u brakeStopped=%u brakeSec=%.1f "
                         "stopSec=%.1f steerSec=%.1f brakeHorns=%u hornDodges=%u drivenTargets=%u gateBypass=%u steerSoldier=%u "
                         "insideDodges=%u stuckAfterBrake=%u contacts=%u hullBox=%u keepClear=%u sweepStops=%u\n",
                         evTime(now), now, i, s.brakeLimited[i], s.brakeStopped[i], s.brakeSec[i], s.stopSec[i], s.steerSec[i], s.brakeHorns[i],
                         s.hornDodges[i], s.drivenTargets[i], s.gateBypass[i], s.steerSoldier[i], s.insideDodges[i],
                         s.stuckAfterBrake[i], s.contacts[i], s.hullBoxPredicts[i], s.keepClears[i], s.sweepStops[i]);
        }
        clearStats(s, i);
        std::map<std::string, TemplateStats>& perTemplate = templateStats(i);
        if (write)
        {
            for (std::map<std::string, TemplateStats>::const_iterator it = perTemplate.begin(); it != perTemplate.end();
                 ++it)
            {
                const TemplateStats& t = it->second;
                std::fprintf(stderr,
                             "[AI runover] ev=vstats t=%.1f gt=%.0f team=%u veh=%s driveSec=%.1f brakeSec=%.1f stopSec=%.1f "
                             "steerSec=%.1f steerSoldier=%u contacts=%u\n",
                             evTime(now), now, i, it->first.c_str(), t.driveSec, t.brakeSec, t.stopSec, t.steerSec, t.steerSoldier,
                             t.contacts);
            }
        }
        perTemplate.clear();
    }
    if (write)
        std::fflush(stderr);
    s.lastReport = now;
}

/// Per-bot event state, so an event line is written when an effect starts, not on every tick.
struct EventState
{
    bool braking;            // the soldier brake limits this driving bot
    bool stopped;            // ... at 0
    double brakeStart;       // game time the current brake episode started
    double lastDodgeHorn;    // horn time of the last logged horn dodge
    unsigned int lastDriven; // last logged driven enter/repair target
    unsigned int lastBypass; // last logged gate-bypass target
    double lastBypassTime;
    double lastBrakeTime;    // game time the soldier brake last limited this driving bot
    double lastSlowDown;     // game time of the previous checkSlowDown, for brakeSec / stopSec
    unsigned int lastContact; // soldier of the last ev=contact line
    double lastContactTime;
    double lastInsideDodge;  // game time of the last logged avoidInsideRadius sidestep
    double lastKeepClear;    // game time of the last logged avoidKeepClear step
    float lastFacingX;       // the vehicle facing (XZ) at the previous checkSlowDown, for the yaw rate
    float lastFacingZ;
    double lastSweepLog;     // game time of the last logged ev=sweep
};

inline EventState* eventState(unsigned int botId)
{
    static EventState states[kMaxHornRecords];
    static bool initialised = false;
    if (!initialised)
    {
        for (unsigned int i = 0; i < kMaxHornRecords; ++i)
        {
            states[i].braking = false;
            states[i].stopped = false;
            states[i].brakeStart = 0.0;
            states[i].lastDodgeHorn = -1.0e9;
            states[i].lastDriven = 0xFFFFFFFFu;
            states[i].lastBypass = 0xFFFFFFFFu;
            states[i].lastBypassTime = -1.0e9;
            states[i].lastBrakeTime = -1.0e9;
            states[i].lastSlowDown = -1.0e9;
            states[i].lastContact = 0xFFFFFFFFu;
            states[i].lastContactTime = -1.0e9;
            states[i].lastInsideDodge = -1.0e9;
            states[i].lastKeepClear = -1.0e9;
            states[i].lastFacingX = 0.0f;
            states[i].lastFacingZ = 0.0f;
            states[i].lastSweepLog = -1.0e9;
        }
        initialised = true;
    }
    return botId < kMaxHornRecords ? &states[botId] : 0;
}

/// One [AI runover] event line: `ev`, the [EV] clock (t=, `evT` when given), game time (gt=), team, the [EV] player id (p=), bot name and id,
/// then `details` (already formatted, starting without a space). Written at runOverLog `minLevel` or
/// above (event lines 2, contact and leg lines 1).
inline void event(const char* ev, double now, int side, const std::string& name, unsigned int botId, int playerId,
                  const char* details, int minLevel = 2, double evT = -1.0e9)
{
    if (logLevel() < minLevel)
        return;
    std::fprintf(stderr, "[AI runover] ev=%s t=%.1f gt=%.1f team=%d p=%d bot=%s id=%u %s\n", ev,
                 evT > -1.0e8 ? evT : evTime(now), now, side, playerId, name.c_str(), botId, details);
    std::fflush(stderr);
}

/// One bot's current drive leg (R1): from the first checkSlowDown in a vehicle to the vehicle change
/// or the end of the calls (exit or death, closed by sweepLegs).
struct Leg
{
    unsigned int vehicle;    // primary handle, 0xFFFFFFFF = no open leg
    std::string vehicleName; // template name
    std::string botName;
    int side;
    int playerId;
    double start;
    double last;
    double startEv;          // the same on the [EV] clock
    double lastEv;
    float startPos[3];
    float lastPos[3];
    double dist;             // path length
    double brakeSec;         // held by the soldier brake (limit above 0)
    double stopSec;          // ... at 0
    double steerSec;         // steering around a friendly soldier (collided object)
    double otherSec;         // limited by vanilla's slow-down (a vehicle ahead) below the soldier limit
    double sweepSec;         // stopped by vehicleSoldierSweep
    unsigned int contacts;
};

inline Leg* leg(unsigned int botId)
{
    static Leg legs[kMaxHornRecords];
    static bool initialised = false;
    if (!initialised)
    {
        for (unsigned int i = 0; i < kMaxHornRecords; ++i)
            legs[i].vehicle = 0xFFFFFFFFu;
        initialised = true;
    }
    return botId < kMaxHornRecords ? &legs[botId] : 0;
}

/// Writes the ev=leg line (runOverLog 1) for an open leg and closes it. `end` is "switch" (another
/// vehicle) or "gone" (no driving call for 2 s: exit, death or round end).
inline void closeLeg(unsigned int botId, const char* end)
{
    Leg* const l = leg(botId);
    if (!l || l->vehicle == 0xFFFFFFFFu)
        return;
    const float dx = l->lastPos[0] - l->startPos[0];
    const float dy = l->lastPos[1] - l->startPos[1];
    const float dz = l->lastPos[2] - l->startPos[2];
    char details[384];
    std::snprintf(details, sizeof(details),
                  "veh=%s start=%.1f sec=%.1f dist=%.0f straight=%.0f brakeSec=%.1f stopSec=%.1f steerSec=%.1f "
                  "otherSec=%.1f sweepSec=%.1f contacts=%u end=%s",
                  l->vehicleName.c_str(), l->startEv, l->last - l->start, l->dist, std::sqrt(dx * dx + dy * dy + dz * dz),
                  l->brakeSec, l->stopSec, l->steerSec, l->otherSec, l->sweepSec, l->contacts, end);
    event("leg", l->last, l->side, l->botName, botId, l->playerId, details, 1, l->lastEv);
    l->vehicle = 0xFFFFFFFFu;
}

/// Closes the legs of bots that have not driven for 2 s (or whose time went backwards, a new round).
/// Runs at most once per second of game time.
inline void sweepLegs(double now)
{
    static double lastSweep = -1.0e9;
    if (now - lastSweep < 1.0 && now >= lastSweep)
        return;
    lastSweep = now;
    for (unsigned int i = 0; i < kMaxHornRecords; ++i)
    {
        Leg* const l = leg(i);
        if (l->vehicle != 0xFFFFFFFFu && (now - l->last > 2.0 || now < l->last))
            closeLeg(i, "gone");
    }
}

} // namespace openbf2runover
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIUTILS_OPENBF2AIRUNOVER_H
