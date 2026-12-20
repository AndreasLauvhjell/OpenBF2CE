// [TEMP] [CHOSEN, not recovered] Bot aim log: the look input a bot soldier turns with, before and after the
// tick-rate scale, and the resulting turn rate.
//
// Off unless the environment variable BF2_LOG_BOTAIM names the log file; with it unset nothing is opened or
// written. The file stops at 5 MB. openbf2(.sv).debug.log 0 also silences it. One line per bot soldier per
// second of real time, written from Soldier::handlePlayerInput.
//
// Columns: tick, t, rate, player (name), rawX/rawY (look per tick after the look factors and the mouse
// speed modifier, before the scale), scale (30 / rate; 1 at 30 Hz), lookX/lookY (what the soldier turns by
// this tick), yawRate/pitchRate (look x rate: the turn per second, in the same unit as the view angles).
// At 30 Hz and at 120 Hz the same aim should give the same yawRate.
//
// [RETIRE-WHEN: bot-aim-tickrate-verified] test tree only.

#ifndef GAME_OBJECTS_GAME_TEMPBOTAIMLOG_H
#define GAME_OBJECTS_GAME_TEMPBOTAIMLOG_H

#include "../../../Core/SimulationTickRate.h"
#include "../../../Core/System.h"
#include "../../../Core/TempLog.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dice {
namespace hfe {
namespace tempbotaim {

// Opens the file named by BF2_LOG_BOTAIM for appending, or returns null.
inline std::FILE* openFile()
{
    const char* const path = std::getenv("BF2_LOG_BOTAIM");
    if (!path || !*path)
        return 0;
    std::FILE* const file = std::fopen(path, "a");
    if (!file)
    {
        std::fprintf(stderr, "[TEMP botaim] cannot open %s\n", path);
        return 0;
    }
    std::fprintf(file, "# [TEMP botaim] bot soldier look per tick, one line per bot per second; rate at open %d Hz; "
                       "stops at 5 MB. Columns: see Game/Objects/Game/TempBotAimLog.h\n",
                 tickrate::ticksPerSecond());
    std::fflush(file);
    return file;
}

inline std::FILE* log()
{
    static std::FILE* const file = openFile();
    return templog::enabled() ? file : 0;
}

inline bool enabled() { return log() != 0; }

// One line for one bot soldier, at most once per second of real time for that soldier.
inline void line(const void* soldier, const char* player, float rawX, float rawY, float scale, float lookX,
                 float lookY)
{
    std::FILE* const file = log();
    if (!file)
        return;
    static long long bytesWritten = 0;
    static bool stopped = false;
    static std::map<const void*, std::chrono::steady_clock::time_point> last;
    if (stopped)
        return;
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    std::map<const void*, std::chrono::steady_clock::time_point>::iterator it = last.find(soldier);
    if (it != last.end() && std::chrono::duration_cast<std::chrono::milliseconds>(now - it->second).count() < 1000)
        return;
    last[soldier] = now;
    if (bytesWritten > 5LL * 1024 * 1024)
    {
        std::fprintf(file, "# size cap of 5 MB reached, logging stopped\n");
        std::fflush(file);
        stopped = true;
        return;
    }
    const float rate = static_cast<float>(tickrate::ticksPerSecond());
    const int written = std::fprintf(file,
        "[TEMP botaim] tick=%d t=%.3f rate=%d player=%s rawX=%.4f rawY=%.4f scale=%.4f lookX=%.4f lookY=%.4f "
        "yawRate=%.2f pitchRate=%.2f\n",
        WorldPref::getTickCount(), WorldPref::getWorldTime(), tickrate::ticksPerSecond(), player ? player : "-",
        rawX, rawY, scale, lookX, lookY, lookX * rate, lookY * rate);
    if (written > 0)
        bytesWritten += written;
    std::fflush(file);
}

} // namespace tempbotaim
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_TEMPBOTAIMLOG_H
