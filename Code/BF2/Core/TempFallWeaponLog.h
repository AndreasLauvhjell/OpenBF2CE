// [TEMP] [CHOSEN, not recovered] Falling weapon log: one line per weapon dropped on a death and one when it
// comes to rest. Read-only: it changes no game state.
//
// Off unless BF2_LOG_FALLWEAPON names a file ("0" is off too). openbf2.debug.log 0 silences it when
// Core/TempLog.h is present. Every line is flushed and starts with the wall clock in microseconds.
//
// [RETIRE-WHEN: falling-weapon-verified] test tree only.

#ifndef CORE_TEMPFALLWEAPONLOG_H
#define CORE_TEMPFALLWEAPONLOG_H

#if defined(__has_include)
#if __has_include("TempLog.h")
#include "TempLog.h"
#define BF2_TEMPFALLWEAPON_HAS_TEMPLOG 1
#endif
#endif

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace tempfallweapon {

inline std::FILE* openFile()
{
    const char* const name = std::getenv("BF2_LOG_FALLWEAPON");
    if (!name || !*name || std::strcmp(name, "0") == 0)
        return 0;
    std::FILE* const out = std::fopen(name, "a");
    if (!out)
    {
        std::fprintf(stderr, "[TEMP fallweapon] cannot open %s\n", name);
        return 0;
    }
    std::fprintf(out, "# [TEMP fallweapon] log. us = wall clock in microseconds\n");
    std::fflush(out);
    std::fprintf(stderr, "[TEMP fallweapon] logging to %s\n", name);
    return out;
}

inline std::FILE* file()
{
    static std::FILE* const out = openFile();
    return out;
}

inline bool on()
{
#if defined(BF2_TEMPFALLWEAPON_HAS_TEMPLOG)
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
    std::fprintf(out, "us=%lld ", us);
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(out, format, arguments);
    va_end(arguments);
    std::fputc('\n', out);
    std::fflush(out);
}

} // namespace tempfallweapon
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPFALLWEAPONLOG_H
