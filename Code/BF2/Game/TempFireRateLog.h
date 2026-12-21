// [TEMP] [CHOSEN, not recovered] Exact fire-rate check log (client and server, read-only).
//
// A short summary file that is rewritten while the game runs, so its size stays small. One row per
// weapon and configured rpm, measured from the ticks the rounds really fired on:
//   set     ObjectTemplate.fire.roundsPerMinute as loaded (shows that the new data is in use)
//   retail  the rate the whole-tick rule floor(ticks per minute / rpm) would give
//   got     the measured rate over continuous fire (3 or more rounds in a row)
//   off     measured ticks minus the ticks the exact schedule should need
//   late    rounds fired 1-2 ticks after the weapon was ready (that restarts the carried remainder)
//   rewinds rounds whose tick was before the previous round of the same stream
//   perTick most rounds of one weapon on a single tick (above 1 only when the rate is above the tick rate)
// Verdict: OK = off within 1 %; LATE = off is larger and late rounds account for more than 1 %;
// WRONG = off is larger without that; few = under 20 measured intervals.
// Rounds of non-AI players also get one line per stream with a wall-clock rate.
//
// On by default. The file is named by BF2_LOG_FIRERATE (a path; "0" turns the log off). Without it
// the name is derived from the test bats' log paths (client BF2_LOG_CAMERA "camera-<run>", server
// OPENBF2_BOTPROFILE_LOG "botprofiles-<run>" become "firerate-<run>"), so no bat change is needed.
// openbf2.debug.log 0 / openbf2.sv.debug.log 0 silence it where Core/TempLog.h exists.
//
// [RETIRE-WHEN: fire-rate-exact-verified] test tree only.

#ifndef GAME_TEMPFIRERATELOG_H
#define GAME_TEMPFIRERATELOG_H

#include "Objects/IObjectTemplate.h"
#include "Objects/IPlayer.h"
#include "Objects/Weapons/FireComponents/ExactFireRate.h"
#include "Objects/Weapons/GenericFireArm.h"
#include "../Core/System.h"
#if __has_include("../Core/TempLog.h")
#include "../Core/TempLog.h"
#define BF2_TEMPFIRERATE_ENABLED() ::dice::hfe::templog::enabled()
#else
#define BF2_TEMPFIRERATE_ENABLED() true
#endif

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <string>
#include <utility>

namespace dice {
namespace hfe {
namespace tempfirerate {

const unsigned int kHoldGapTicks = 2;
const unsigned int kMinStreamRounds = 3;
const unsigned long kFewIntervals = 20;
const std::size_t kPlayerLines = 40;

// Totals of one weapon at one configured rpm.
struct Row
{
    Row()
        : fired(0), streams(0), intervals(0), ticks(0), idealTicks(0), late(0), lateTicks(0),
          rewinds(0), maxPerTick(0)
    {
    }
    unsigned long fired, streams, intervals, ticks, idealTicks, late, lateTicks, rewinds, maxPerTick;
};

// The running stream of one fire component.
struct Stream
{
    Stream()
        : rpm(0), firstTick(0), lastTick(0), completeTick(0), rounds(0), idealTicks(0), late(0),
          lateTicks(0), tickRounds(0), idealQ16(0), serial(0)
    {
    }
    std::string weapon;
    int rpm;
    unsigned int firstTick, lastTick, completeTick, rounds, idealTicks, late, lateTicks, tickRounds;
    unsigned long long idealQ16;
    unsigned long serial;
    std::chrono::steady_clock::time_point firstTime;
};

typedef std::map<std::pair<std::string, int>, Row> Rows;
typedef std::deque<std::pair<unsigned long, std::string> > PlayerLines;

struct State
{
    State() : lastWriteTick(0), nextSerial(0), written(false), pending(false) {}
    Rows rows;
    std::map<const void*, Stream> streams;
    PlayerLines playerLines;
    unsigned int lastWriteTick;
    unsigned long nextSerial;
    bool written;
    bool pending;
};

inline State& state()
{
    static State value;
    return value;
}

inline const char* sideName()
{
#if DEDICATED
    return "server";
#else
    return "client";
#endif
}

// Empty when BF2_LOG_FIRERATE is "0".
inline std::string logPath()
{
    const char* const named = std::getenv("BF2_LOG_FIRERATE");
    if (named && *named)
        return std::string(named) == "0" ? std::string() : std::string(named);
#if DEDICATED
    const char* const source = std::getenv("OPENBF2_BOTPROFILE_LOG");
    const std::string prefix = "botprofiles-";
#else
    const char* const source = std::getenv("BF2_LOG_CAMERA");
    const std::string prefix = "camera-";
#endif
    if (source && *source)
    {
        std::string path(source);
        const std::string::size_type slash = path.find_last_of("\\/");
        const std::string::size_type nameAt = slash == std::string::npos ? 0 : slash + 1;
        if (path.compare(nameAt, prefix.size(), prefix) == 0)
        {
            path.replace(nameAt, prefix.size(), "firerate-");
            return path;
        }
    }
    return std::string("openbf2-firerate-") + sideName() + ".log";
}

inline const char* verdict(const Row& row)
{
    if (row.intervals < kFewIntervals)
        return "few";
    const unsigned long off = row.ticks > row.idealTicks ? row.ticks - row.idealTicks
                                                         : row.idealTicks - row.ticks;
    if (off * 100ul <= row.idealTicks)
        return "OK";
    return row.lateTicks * 100ul > row.idealTicks ? "LATE" : "WRONG";
}

// Replaces the file with the current summary.
inline void write(unsigned int tick)
{
    static const std::string path = logPath();
    if (path.empty())
        return;
    std::FILE* const out = std::fopen(path.c_str(), "w");
    static bool reported = false;
    if (!reported)
    {
        reported = true;
        std::fprintf(stderr, out ? "[TEMP firerate] logging to %s\n"
                                 : "[TEMP firerate] cannot open %s\n",
                     path.c_str());
    }
    if (!out)
        return;

    State& s = state();
    const int ticksPerMinute = world::exactFireRateTicksPerMinute();
    unsigned long ok = 0, late = 0, wrong = 0, few = 0;
    for (Rows::const_iterator it = s.rows.begin(); it != s.rows.end(); ++it)
    {
        const std::string result = verdict(it->second);
        if (result == "OK")
            ++ok;
        else if (result == "LATE")
            ++late;
        else if (result == "WRONG")
            ++wrong;
        else
            ++few;
    }
    std::fprintf(out, "# [TEMP firerate] %s log, rewritten while the game runs. hz=%d tick=%u\n",
                 sideName(), ticksPerMinute / 60, tick);
    std::fprintf(out, "RESULT OK=%lu LATE=%lu WRONG=%lu few=%lu\n", ok, late, wrong, few);
    std::fprintf(out, "# verdict weapon set retail got fired intervals streams off late lateTicks "
                      "rewinds perTick\n");

    // Problems first.
    const char* const order[] = { "WRONG", "LATE", "OK", "few" };
    for (int group = 0; group < 4; ++group)
    {
        for (Rows::const_iterator it = s.rows.begin(); it != s.rows.end(); ++it)
        {
            const Row& row = it->second;
            const std::string result = verdict(row);
            if (result != order[group])
                continue;
            const int rpm = it->first.second;
            const int wholeTicks = ticksPerMinute / rpm;
            const double retail = static_cast<double>(ticksPerMinute)
                / (wholeTicks > 0 ? wholeTicks : 1);
            const double got = row.ticks > 0
                ? static_cast<double>(row.intervals) * ticksPerMinute / row.ticks : 0.0;
            std::fprintf(out, "%s %s set=%d retail=%.1f got=%.1f fired=%lu intervals=%lu "
                              "streams=%lu off=%ld late=%lu lateTicks=%lu rewinds=%lu perTick=%lu\n",
                         result.c_str(), it->first.first.c_str(), rpm, retail, got, row.fired,
                         row.intervals, row.streams,
                         static_cast<long>(row.ticks) - static_cast<long>(row.idealTicks),
                         row.late, row.lateTicks, row.rewinds, row.maxPerTick);
        }
    }

    std::fprintf(out, "# player streams, newest last\n");
    for (PlayerLines::const_iterator it = s.playerLines.begin(); it != s.playerLines.end(); ++it)
        std::fprintf(out, "%s\n", it->second.c_str());
    std::fclose(out);
}

// Adds or replaces the line of one stream.
inline void playerLine(const Stream& stream, const std::string& player, int ticksPerMinute)
{
    const unsigned int ticks = stream.lastTick - stream.firstTick;
    const double seconds = std::chrono::duration_cast<std::chrono::duration<double> >(
        std::chrono::steady_clock::now() - stream.firstTime).count();
    const double intervals = static_cast<double>(stream.rounds - 1);
    char text[256];
    std::snprintf(text, sizeof(text),
                  "player=\"%.40s\" weapon=%.64s set=%d rounds=%u ticks=%u ideal=%u got=%.1f "
                  "wall=%.1f late=%u",
                  player.c_str(), stream.weapon.c_str(), stream.rpm, stream.rounds, ticks,
                  stream.idealTicks, ticks > 0 ? intervals * ticksPerMinute / ticks : 0.0,
                  seconds > 0.0 ? intervals * 60.0 / seconds : 0.0, stream.late);
    PlayerLines& lines = state().playerLines;
    for (PlayerLines::iterator it = lines.begin(); it != lines.end(); ++it)
    {
        if (it->first == stream.serial)
        {
            it->second = text;
            return;
        }
    }
    lines.push_back(std::make_pair(stream.serial, std::string(text)));
    if (lines.size() > kPlayerLines)
        lines.pop_front();
}

// Records one round: fired at fireTick, the weapon ready again at completeTick.
inline void shot(const void* component, world::GenericFireArm* firearm, int rpm,
                 unsigned int fireTick, unsigned int completeTick)
{
    if (!BF2_TEMPFIRERATE_ENABLED() || rpm <= 0 || !firearm)
        return;

    State& s = state();
    const int ticksPerMinute = world::exactFireRateTicksPerMinute();
    const unsigned int hz = static_cast<unsigned int>(ticksPerMinute / 60);
    const std::string& weapon = firearm->getTemplate()->getName();

    const std::pair<std::string, int> key(weapon, rpm);
    const bool newRow = s.rows.find(key) == s.rows.end();
    Row& row = s.rows[key];
    ++row.fired;

    Stream& stream = s.streams[component];
    bool same = stream.rounds > 0 && stream.rpm == rpm && stream.weapon == weapon;
    if (same && fireTick < stream.lastTick)
    {
        ++row.rewinds;
        same = false;
    }
    const bool continued = same && fireTick >= stream.completeTick
        && fireTick - stream.completeTick <= kHoldGapTicks;

    if (continued)
    {
        const unsigned int gap = fireTick - stream.completeTick;
        const unsigned int idealBefore = stream.idealTicks;
        stream.idealQ16 +=
            (static_cast<unsigned long long>(ticksPerMinute) << 16) / static_cast<unsigned int>(rpm);
        stream.idealTicks = static_cast<unsigned int>(stream.idealQ16 >> 16);
        ++stream.rounds;
        stream.late += gap > 0 ? 1u : 0u;
        stream.lateTicks += gap;
        if (stream.rounds == kMinStreamRounds)
        {
            ++row.streams;
            row.intervals += stream.rounds - 1;
            row.ticks += fireTick - stream.firstTick;
            row.idealTicks += stream.idealTicks;
            row.late += stream.late;
            row.lateTicks += stream.lateTicks;
        }
        else if (stream.rounds > kMinStreamRounds)
        {
            ++row.intervals;
            row.ticks += fireTick - stream.lastTick;
            row.idealTicks += stream.idealTicks - idealBefore;
            row.late += gap > 0 ? 1u : 0u;
            row.lateTicks += gap;
        }
    }
    else
    {
        stream = Stream();
        stream.weapon = weapon;
        stream.rpm = rpm;
        stream.firstTick = fireTick;
        stream.rounds = 1;
        stream.serial = ++s.nextSerial;
        stream.firstTime = std::chrono::steady_clock::now();
    }
    if (stream.rounds > 1 && fireTick == stream.lastTick)
        ++stream.tickRounds;
    else
        stream.tickRounds = 1;
    if (stream.tickRounds > row.maxPerTick)
        row.maxPerTick = stream.tickRounds;
    stream.lastTick = fireTick;
    stream.completeTick = completeTick;

    bool playerProgress = false;
    if (stream.rounds >= kMinStreamRounds)
    {
        const world::IPlayer* const player = firearm->getPlayerByForce();
        if (player && !player->getIsAIPlayer())
        {
            playerLine(stream, player->getName(), ticksPerMinute);
            s.pending = true;
            playerProgress = stream.rounds % 10 == 0;
        }
    }
    if (newRow)
        s.pending = true;

    // Every 10 s; after 1 s when there is something new; at once every 10th round of a player.
    const unsigned int elapsed = fireTick >= s.lastWriteTick ? fireTick - s.lastWriteTick : ~0u;
    if (!s.written || playerProgress || elapsed >= 10u * hz || (s.pending && elapsed >= hz))
    {
        s.written = true;
        s.pending = false;
        s.lastWriteTick = fireTick;
        write(fireTick);
    }
}

} // namespace tempfirerate
} // namespace hfe
} // namespace dice

#undef BF2_TEMPFIRERATE_ENABLED

#endif // GAME_TEMPFIRERATELOG_H
