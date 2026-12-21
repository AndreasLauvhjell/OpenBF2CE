// [TEMP] [CHOSEN, not recovered] Crouch toggle log: setting changes, latch flips and latch resets
// (Game/GameClient/CrouchToggle.cpp). Read-only: it changes no game state.
//
// Off unless BF2_LOG_CROUCHTOGGLE names a file ("0" is off too). openbf2.debug.log 0 silences it when
// Core/TempLog.h is present. Every line is flushed, starts with the wall clock in microseconds and
// carries the prefix "[TEMP crouchtoggle]".
//
// [RETIRE-WHEN: crouch-toggle-verified] test tree only.

#ifndef CORE_TEMPCROUCHTOGGLELOG_H
#define CORE_TEMPCROUCHTOGGLELOG_H

#if defined(__has_include)
#if __has_include("TempLog.h")
#include "TempLog.h"
#define BF2_TEMPCROUCHTOGGLE_HAS_TEMPLOG 1
#endif
#endif

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace tempcrouchtoggle {

inline std::FILE* openFile()
{
    const char* const name = std::getenv("BF2_LOG_CROUCHTOGGLE");
    if (!name || !*name || std::strcmp(name, "0") == 0)
        return 0;
    std::FILE* const out = std::fopen(name, "a");
    if (!out)
    {
        std::fprintf(stderr, "[TEMP crouchtoggle] cannot open %s\n", name);
        return 0;
    }
    std::fprintf(out, "# [TEMP crouchtoggle] log. us = wall clock in microseconds\n");
    std::fflush(out);
    std::fprintf(stderr, "[TEMP crouchtoggle] logging to %s\n", name);
    return out;
}

inline std::FILE* file()
{
    static std::FILE* const out = openFile();
    return out;
}

inline bool on()
{
#if defined(BF2_TEMPCROUCHTOGGLE_HAS_TEMPLOG)
    if (!templog::enabled())
        return false;
#endif
    return file() != 0;
}

// Call only after on() answered true.
inline void write(const char* format, ...)
{
    std::FILE* const out = file();
    if (!out)
        return;
    const long long us = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    std::fprintf(out, "us=%lld [TEMP crouchtoggle] ", us);
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(out, format, arguments);
    va_end(arguments);
    std::fputc('\n', out);
    std::fflush(out);
}

} // namespace tempcrouchtoggle
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPCROUCHTOGGLELOG_H
