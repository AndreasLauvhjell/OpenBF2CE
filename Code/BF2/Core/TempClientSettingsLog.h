// [TEMP] [CHOSEN, not recovered] Client settings log: settings files run, menu reads and writes, raw
// mouse switches. Read-only: it changes no game state.
//
// Off unless BF2_LOG_CLIENTSETTINGS names a file ("0" is off too). openbf2.debug.log 0 silences it when
// Core/TempLog.h is present. Every line is flushed and starts with the wall clock in microseconds.
//
// [RETIRE-WHEN: client-settings-verified] test tree only.

#ifndef CORE_TEMPCLIENTSETTINGSLOG_H
#define CORE_TEMPCLIENTSETTINGSLOG_H

#if defined(__has_include)
#if __has_include("TempLog.h")
#include "TempLog.h"
#define BF2_TEMPCLIENTSETTINGS_HAS_TEMPLOG 1
#endif
#endif

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace tempclientsettings {

inline std::FILE* openFile()
{
    const char* const name = std::getenv("BF2_LOG_CLIENTSETTINGS");
    if (!name || !*name || std::strcmp(name, "0") == 0)
        return 0;
    std::FILE* const out = std::fopen(name, "a");
    if (!out)
    {
        std::fprintf(stderr, "[TEMP clientsettings] cannot open %s\n", name);
        return 0;
    }
    std::fprintf(out, "# [TEMP clientsettings] log. us = wall clock in microseconds\n");
    std::fflush(out);
    std::fprintf(stderr, "[TEMP clientsettings] logging to %s\n", name);
    return out;
}

inline std::FILE* file()
{
    static std::FILE* const out = openFile();
    return out;
}

inline bool on()
{
#if defined(BF2_TEMPCLIENTSETTINGS_HAS_TEMPLOG)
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

} // namespace tempclientsettings
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPCLIENTSETTINGSLOG_H
