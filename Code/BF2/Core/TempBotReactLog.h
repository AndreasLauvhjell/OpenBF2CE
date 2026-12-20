// [TEMP] [CHOSEN, not recovered] Bot reaction time and hit log (server only).
//
// Off unless the environment variable BF2_LOG_BOTREACT names the log file. The file stops at 5 MB.
// openbf2.sv.debug.log 0 silences the server lines. Both the server image and the AIDLL image append to the same
// file; each line is flushed. "ms" is a process-wide steady clock, so lines of both images can be joined.
//
//   see  ms bot kind(new|again) dist x y z unseen game    a bot got direct sight of an enemy soldier (AIDLL)
//   fire ms tick rate bot target dist aimErr shotErr x y z  first round of a burst (0.7 s without a round before):
//                                                          degrees from the nearest enemy to the weapon direction
//                                                          (aimErr) and to the projectile direction (shotErr)
//   win  ms tick rate bot sec rounds hits aimErr           per bot, about one second of rounds and hits
//
// Reaction time = fire.ms - see.ms of the same bot and place (tools/botreact/read_botreact.py).
//
// [RETIRE-WHEN: bot-aim-tickrate-verified] test tree only.

#ifndef CORE_TEMPBOTREACTLOG_H
#define CORE_TEMPBOTREACTLOG_H

#include "TempLog.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dice {
namespace hfe {
namespace tempbotreact {

inline std::FILE* openFile()
{
    const char* const path = std::getenv("BF2_LOG_BOTREACT");
    if (!path || !*path)
        return 0;
    std::FILE* const file = std::fopen(path, "a");
    if (!file)
        std::fprintf(stderr, "[TEMP botreact] cannot open %s\n", path);
    return file;
}

inline std::FILE* log()
{
    static std::FILE* const file = openFile();
    if (!file || !templog::enabled())
        return 0;
    std::fseek(file, 0, SEEK_END);              // the other image appends to the same file
    return std::ftell(file) < 5L * 1024L * 1024L ? file : 0;
}

inline bool enabled() { return log() != 0; }

inline long long milliseconds()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline void see(int bot, bool again, float dist, float x, float y, float z, double unseen, double gameTime)
{
    std::FILE* const file = log();
    if (!file)
        return;
    std::fprintf(file, "see ms=%lld bot=%d kind=%s dist=%.1f x=%.1f y=%.1f z=%.1f unseen=%.2f game=%.3f\n",
                 milliseconds(), bot, again ? "again" : "new", dist, x, y, z, unseen, gameTime);
    std::fflush(file);
}

/// One bot's running totals.
struct Window
{
    long long start;
    long long lastRound;
    int rounds;
    int hits;
    float aimErrorSum;
    int aimErrorCount;
};

inline Window& window(int bot)
{
    static std::map<int, Window> windows;
    const std::map<int, Window>::iterator found = windows.find(bot);
    if (found != windows.end())
        return found->second;
    const Window empty = { 0, 0, 0, 0, 0.0f, 0 };
    return windows.insert(std::make_pair(bot, empty)).first->second;
}

// Writes and restarts a window that is at least a second old.
inline void rollWindow(Window& w, int bot, long long now, int tick, int rate)
{
    if (w.start != 0 && now - w.start < 1000)
        return;
    std::FILE* const file = log();
    if (file && (w.rounds != 0 || w.hits != 0))
    {
        std::fprintf(file, "win ms=%lld tick=%d rate=%d bot=%d sec=%.2f rounds=%d hits=%d aimErr=%.2f\n", now, tick,
                     rate, bot, static_cast<double>(now - w.start) / 1000.0, w.rounds, w.hits,
                     w.aimErrorCount ? w.aimErrorSum / static_cast<float>(w.aimErrorCount) : -1.0f);
        std::fflush(file);
    }
    w.start = now;
    w.rounds = 0;
    w.hits = 0;
    w.aimErrorSum = 0.0f;
    w.aimErrorCount = 0;
}

/// One real round of a bot soldier. aimError < 0: no enemy to measure against.
inline void round(int bot, int tick, int rate, int target, float dist, float aimError, float shotError, float x,
                  float y, float z)
{
    std::FILE* const file = log();
    if (!file)
        return;
    const long long now = milliseconds();
    Window& w = window(bot);
    rollWindow(w, bot, now, tick, rate);
    ++w.rounds;
    if (aimError >= 0.0f)
    {
        w.aimErrorSum += aimError;
        ++w.aimErrorCount;
    }
    if (w.lastRound == 0 || now - w.lastRound >= 700)
    {
        std::fprintf(file, "fire ms=%lld tick=%d rate=%d bot=%d target=%d dist=%.1f aimErr=%.2f shotErr=%.2f "
                           "x=%.1f y=%.1f z=%.1f\n",
                     now, tick, rate, bot, target, dist, aimError, shotError, x, y, z);
        std::fflush(file);
    }
    w.lastRound = now;
}

/// One damage call of a bot on an enemy soldier.
inline void hit(int bot, int tick, int rate)
{
    if (!log())
        return;
    const long long now = milliseconds();
    Window& w = window(bot);
    rollWindow(w, bot, now, tick, rate);
    ++w.hits;
}

} // namespace tempbotreact
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPBOTREACTLOG_H
