// [TEMP] [CHOSEN, not recovered] Recoil log for openbf2.sv.recoil.firstFrameKickRestored.
//
// Off unless the environment variable BF2_LOG_RECOILKICK names the log file. The file stops at 5 MB.
// openbf2(.sv).debug.log 0 also silences it. One line per tick and human soldier while the pitch recoil is not
// zero: side, tick, rate, the switch, ticks since the shot, the shot's recoil force and the pitch change of this
// tick. The sum of "pitch" per shot is the figure to compare between 0 and 1 and between 30 and 120 Hz.
//
// [RETIRE-WHEN: recoil-first-frame-verified] test tree only.

#ifndef CORE_TEMPRECOILKICKLOG_H
#define CORE_TEMPRECOILKICKLOG_H

#include "SimulationTickRate.h"
#include "TempLog.h"

#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace temprecoilkick {

inline std::FILE* openFile()
{
    const char* const path = std::getenv("BF2_LOG_RECOILKICK");
    if (!path || !*path)
        return 0;
    std::FILE* const file = std::fopen(path, "a");
    if (!file)
        std::fprintf(stderr, "[TEMP recoilkick] cannot open %s\n", path);
    return file;
}

inline std::FILE* log()
{
    static std::FILE* const file = openFile();
    if (!file || !templog::enabled() || std::ftell(file) >= 5L * 1024L * 1024L)
        return 0;
    return file;
}

inline bool enabled() { return log() != 0; }

inline void line(bool server, int tick, bool restored, int ticksSinceShot, float force, float pitch)
{
    std::FILE* const file = log();
    if (!file)
        return;
    std::fprintf(file, "[TEMP recoilkick] side=%s tick=%d rate=%d restored=%d since=%d force=%.5f pitch=%.6f\n",
                 server ? "server" : "client", tick, tickrate::ticksPerSecond(), restored ? 1 : 0, ticksSinceShot,
                 force, pitch);
    std::fflush(file);
}

} // namespace temprecoilkick
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPRECOILKICKLOG_H
