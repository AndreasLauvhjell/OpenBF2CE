// [CHOSEN, not recovered] Personal mod: the per-player block of the bot jet sortie log, shared by the
// dedicated server image (Game/Main/OpenBF2AiPlaneSortieLog.cpp, which publishes it, writes the clock
// and the sortie id and reads the rest) and the AIDLL (BBPFire3d.cpp and PlaneControl.cpp, which write
// the flight-control state, the return-to-centre episodes and the attack passes, and HeliControl.cpp,
// which writes the heli* fields of a helicopter sortie).
//
// The server publishes one OpenBF2AiPlaneSortieStats in the class manager under
// kOpenBF2AiPlaneSortieStatsName when GameServer is constructed. The AIDLL finds no singleton in any
// other image and then writes nothing. The block is a plain struct with no virtual functions and no
// library types, written and read in the same process on the game thread by two images built with the
// same compiler. Logging only: nothing in it feeds back into a bot's decisions.
//
// The line printers below are shared so that a line is identical whichever image ends it (the AIDLL
// when the bot itself ends an episode, the server when the sortie ends first).

#ifndef AI_AIINTERFACE_OPENBF2AIPLANESORTIESTATS_H
#define AI_AIINTERFACE_OPENBF2AIPLANESORTIESTATS_H

#include <cstdio>
#include <cstring>

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the bot jet sortie block.
static const char* const kOpenBF2AiPlaneSortieStatsName = "OpenBF2AiPlaneSortieStats";

/// Per-player bot jet sortie state, indexed by player id (0..255, the [EV] p= id space).
struct OpenBF2AiPlaneSortieStats
{
    enum { kMaxPlayers = 256, kMaxPasses = 10, kNameLength = 32, kTagLength = 16 };

    /// A gap between two return-plan ticks longer than this (seconds) starts a new return.
    static float returnGap() { return 1.0f; }

    /// A gap between two control ticks longer than this (seconds) is not counted as flight time.
    static float controlGap() { return 1.0f; }

    /// An attack pass with no aim tick for this long (seconds) has ended (end=timeout).
    static float passGap() { return 2.0f; }

    /// minAgl / ahm before the first sample.
    static float noAgl() { return 1.0e9f; }

    struct Entry
    {
        // sortie identity, written by the server at sortie start
        int sortieId;               // id= of the open sortie (round-local counter per jet entry), 0 = none

        // return-to-centre counters and the open return episode (AIDLL BBPFire3d)
        int returns;                // return-to-centre plans that started flying
        float returnSeconds;        // seconds spent flying them
        double lastTick;            // clock of the last return-plan tick, 0 = none yet
        bool returnOpen;            // an episode is being flown
        double returnStart;         // clock at its first tick
        float returnFrom[3];        // jet position at its first tick
        float returnTarget[3];      // the point the latest return plan flies to
        bool returnTargetSet;       // returnTarget was written by a plan of this sortie

        // flight control (AIDLL PlaneControl), refreshed on every towardsPoint / aimAtDirection call
        double controlTime;         // clock of the last call, 0 = none this sortie
        float controlDt;            // seconds since the call before it (0 after a gap)
        float minAgl;               // lowest airborne height above the terrain (ground or water), noAgl = none
        float ahm;                  // AerialHeightMap ground height under the jet, noAgl = no grid / outside it
        float wantedBank;           // the clamped wanted bank added to the roll input (controller units)
        float altitudeFactor;       // 0..1 climb demand from the terrain look-ahead
        float throttle;             // throttle input set
        float stickPitch;           // pitch input set (-1..1)
        float stickRoll;            // roll input set (-1..1)
        int pullUps;                // rising edges of altitudeFactor > 0.5
        bool altitudeHigh;          // altitudeFactor > 0.5 on the last call
        float climbLimitSec;        // seconds the over-climb clamp lowered the pitch demand
        float attackSec;            // seconds of control calls with the Fire behaviour active
        float idleSec;              // seconds of control calls with the Idle behaviour active
        int behaviourIdPlus1;       // active behaviour id + 1 at the last name lookup, 0 = none yet
        int behaviourKind;          // 1 = Fire, 2 = Idle, 0 = any other
        char behaviour[kTagLength]; // active behaviour name (the AI's own) or "-"; the server shows
                                    // takeoff before isAirBorn and returnCentre during an episode
        char plan[kTagLength];      // moveTo (PlaneMoveTo / PlaneMoveToObject) or aimAt (PlaneAimAt)
        char target[kTagLength];    // firing target: air / ground / none

        // the open attack pass (AIDLL PlaneControl::aimAtDirection)
        int passes;                 // passes started this sortie (lines capped at kMaxPasses)
        bool passOpen;
        bool passPulledUp;          // altitudeFactor > 0.5 during the pass
        bool passReleased;          // the fire input was pressed during the pass
        double passStart;           // clock of the first aim tick
        double passLastAim;         // clock of the latest aim tick
        float passStartAgl;
        double passReleaseTime;
        float passReleaseAgl;
        char passWeapon[kNameLength];
        char passTarget[kTagLength];
        float lastAgl;              // height above the terrain at the last control call
        bool airborne;              // Bot::isAirBorn at the last control call
        char vehicle[kNameLength];  // the jet's name as the AIDLL knows it (for AIDLL-ended lines)

        // helicopter sortie (AIDLL HeliControl::moveToPoint), appended for the heliSortie line
        int heliSortieId;           // id= of the open helicopter sortie, 0 = none (the AIDLL writes nothing)
        int heliClass;              // 0 unknown, 1 attack (equipment type Helicopter), 2 transport
                                    // (TransportHelicopter), 3 any other equipment type
        double heliControlTime;     // clock of the last moveToPoint call, 0 = none this sortie
        float heliTravelSec;        // airborne seconds more than heliTravelDistance() from the move goal
        float heliTravelDist;       // metres flown during heliTravelSec (speed * dt)
        int heliTurnSlowed;         // turn slow-downs (rising edges of the turn > heliTurnSlowAngle branch)
        bool heliTurnSlowedLast;    // the last moveToPoint call took the turn slow-down branch
        float heliClimbCutSec;      // seconds of moveToPoint calls with altitudeFactor > 0.5
        float heliAimSec;           // seconds of moveToPoint calls made by aimAtDirection (not travel)
    };

    /// Horizontal distance to the move goal (m) beyond which a helicopter counts as travelling.
    static float heliTravelDistance() { return 50.0f; }

    double clock;                   // server clock (seconds), written by the server every frame
    int logPlane;                   // openbf2.sv.ailog.plane: 0 = no [AI plane] lines
    Entry players[kMaxPlayers];

    /// Clears one player's state (sortie start). `sortieId` is the new sortie's id.
    void reset(int playerId, int sortieId)
    {
        if (playerId < 0 || playerId >= kMaxPlayers)
            return;
        Entry& entry = players[playerId];
        std::memset(&entry, 0, sizeof(entry));
        entry.sortieId = sortieId;
        entry.minAgl = noAgl();
        entry.ahm = noAgl();
        copy(entry.behaviour, "-");
        copy(entry.plan, "-");
        copy(entry.target, "-");
        copy(entry.vehicle, "-");
    }

    /// Copies `text` into a fixed buffer, cut to fit.
    template <int N>
    static void copy(char (&out)[N], const char* text)
    {
        std::strncpy(out, text ? text : "-", N - 1);
        out[N - 1] = 0;
    }

    /// One coordinate triple or "-", for "%s".
    static const char* fmt3(char (&out)[48], const float v[3], bool valid)
    {
        if (!valid)
            copy(out, "-");
        else
            std::snprintf(out, sizeof(out), "%.0f,%.0f,%.0f", v[0], v[1], v[2]);
        return out;
    }

    /// Prints and closes the player's open return-to-centre episode. `end`: inside (the bot is back in
    /// the combat area), gap (no return tick for returnGap), sortie (the sortie ended first).
    void endReturn(int playerId, int team, const char* end)
    {
        if (playerId < 0 || playerId >= kMaxPlayers)
            return;
        Entry& entry = players[playerId];
        if (!entry.returnOpen)
            return;
        entry.returnOpen = false;
        if (!logPlane)
            return;
        const double endTime = std::strcmp(end, "inside") == 0 ? clock : entry.lastTick;
        const double duration = endTime - entry.returnStart;
        char from[48], target[48];
        std::fprintf(stderr,
                     "[AI plane] ev=returnCentre p=%d t=%.1f team=%d id=%d veh=%s start=%.1f dur=%.1f end=%s "
                     "pos=%s target=%s\n",
                     playerId, clock, team, entry.sortieId, entry.vehicle, entry.returnStart,
                     duration > 0.0 ? duration : 0.0, end, fmt3(from, entry.returnFrom, true),
                     fmt3(target, entry.returnTarget, entry.returnTargetSet));
    }

    /// Records one tick of a return-to-centre plan at the current clock; `position` is the jet's.
    /// A tick after a gap longer than returnGap ends the open episode (end=gap) and starts a new one.
    void noteReturnTick(int playerId, int team, const float position[3])
    {
        if (playerId < 0 || playerId >= kMaxPlayers)
            return;
        Entry& entry = players[playerId];
        const double gap = clock - entry.lastTick;
        if (entry.lastTick > 0.0 && gap >= 0.0 && gap <= returnGap())
            entry.returnSeconds += static_cast<float>(gap);
        else
        {
            ++entry.returns;
            endReturn(playerId, team, "gap");
            entry.returnOpen = true;
            entry.returnStart = clock;
            entry.returnFrom[0] = position[0];
            entry.returnFrom[1] = position[1];
            entry.returnFrom[2] = position[2];
        }
        entry.lastTick = clock;
    }

    /// Prints and closes the player's open attack pass. `end`: release, abort or timeout; `reason`
    /// says why an unreleased pass ended (pullUp, moveTo, timeout, death, left) or "-".
    void endPass(int playerId, int team, const char* end, const char* reason)
    {
        if (playerId < 0 || playerId >= kMaxPlayers)
            return;
        Entry& entry = players[playerId];
        if (!entry.passOpen)
            return;
        entry.passOpen = false;
        if (!logPlane || entry.passes > kMaxPasses)
            return;
        char releaseTime[16] = "-", releaseAgl[16] = "-";
        if (entry.passReleased)
        {
            std::snprintf(releaseTime, sizeof(releaseTime), "%.1f", entry.passReleaseTime);
            std::snprintf(releaseAgl, sizeof(releaseAgl), "%.0f", entry.passReleaseAgl);
        }
        const double duration = entry.passLastAim - entry.passStart;
        std::fprintf(stderr,
                     "[AI plane] ev=pass p=%d t=%.1f team=%d id=%d veh=%s n=%d diveT=%.1f diveAgl=%.0f rel=%s "
                     "relAgl=%s wpn=%s tgt=%s dur=%.1f end=%s reason=%s\n",
                     playerId, clock, team, entry.sortieId, entry.vehicle, entry.passes, entry.passStart,
                     entry.passStartAgl, releaseTime, releaseAgl, entry.passReleased ? entry.passWeapon : "-",
                     entry.passTarget, duration > 0.0 ? duration : 0.0, entry.passReleased ? "release" : end,
                     entry.passReleased ? "-" : reason);
    }
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AIPLANESORTIESTATS_H
