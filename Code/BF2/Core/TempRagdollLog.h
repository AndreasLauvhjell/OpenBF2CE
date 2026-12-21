// [TEMP] [CHOSEN, not recovered] Log for the ragdoll step 1 changes: death kick, first network state,
// client hand-over, sleep and limb speeds during the first seconds. Read-only: it changes no game state.
//
// One "corpse" line per body (key=value) sums it up for batch scripts. BF2_LOG_RAGDOLL_MOTION=0 drops
// the ten-per-second motion lines, for long runs.
// Round 2: a "corpsex" line per body (same id: death extras, force steps, first ten step speeds, network
// states, hand-over, wakes) and a "blast" line per explosion force on a soldier (GameLogicExplosion.cpp).
//
// Off unless BF2_LOG_RAGDOLL names a file ("0" is off too). Server and client need different files.
// openbf2.debug.log 0 / openbf2.sv.debug.log 0 silence it. Every line is flushed and starts with the
// wall clock in microseconds. The file stops growing at kMaxBytes.
//
// [RETIRE-WHEN: ragdoll-step1-verified] test tree only.

#ifndef CORE_TEMPRAGDOLLLOG_H
#define CORE_TEMPRAGDOLLLOG_H

#include "TempLog.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace tempragdoll {

const unsigned long kMaxBytes = 200ul * 1024ul * 1024ul;

inline std::FILE* openFile()
{
    const char* const named = std::getenv("BF2_LOG_RAGDOLL");
    if (!named || !*named || (named[0] == '0' && !named[1]))
        return 0;
    std::FILE* const file = std::fopen(named, "a");
    if (!file)
        std::fprintf(stderr, "[TEMP ragdoll] cannot open %s\n", named);
    return file;
}

inline std::FILE* file()
{
    static std::FILE* const opened = openFile();
    return opened;
}

inline bool enabled()
{
    return ::dice::hfe::templog::enabled() && file() != 0;
}

/// False when BF2_LOG_RAGDOLL_MOTION is "0".
inline bool motionWanted()
{
    static const char* const value = std::getenv("BF2_LOG_RAGDOLL_MOTION");
    return !(value && value[0] == '0' && !value[1]);
}

inline void line(const char* format, ...)
{
    static unsigned long written = 0;
    if (!enabled() || written >= kMaxBytes)
        return;
    std::FILE* const out = file();
    const long long micros = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    int count = std::fprintf(out, "us=%lld ", micros);
    va_list args;
    va_start(args, format);
    count += std::vfprintf(out, format, args);
    va_end(args);
    count += std::fprintf(out, "\n");
    std::fflush(out);
    if (count > 0)
        written += static_cast<unsigned long>(count);
}

} // namespace tempragdoll
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPRAGDOLLLOG_H
