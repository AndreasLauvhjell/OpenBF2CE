// [TEMP] [CHOSEN, not recovered] Console Tab log for openbf2.console.TABfirststructonly: each value set,
// each Tab press (line, press number, switch), every line the list prints and a summary per press.
// Read-only: it changes no game state.
//
// Every line starts with the local date and time, like the [TEMP] chat log, so a Tab press or a search
// can be matched with a step number typed in chat. The command search and the new switches log here too.
//
// Off unless BF2_LOG_CONSOLETAB names a file ("0" is off too). openbf2.debug.log 0 silences it when
// Core/TempLog.h is present. Every line is flushed.
//
// [RETIRE-WHEN: console-tab-groups-verified] test tree only.

#ifndef CORE_TEMPCONSOLETABLOG_H
#define CORE_TEMPCONSOLETABLOG_H

#if defined(__has_include)
#if __has_include("TempLog.h")
#include "TempLog.h"
#define BF2_TEMPCONSOLETAB_HAS_TEMPLOG 1
#endif
#endif

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace dice {
namespace hfe {
namespace tempconsoletab {

inline std::FILE* openFile()
{
    const char* const name = std::getenv("BF2_LOG_CONSOLETAB");
    if (!name || !*name || std::strcmp(name, "0") == 0)
        return 0;
    std::FILE* const out = std::fopen(name, "a");
    if (!out)
    {
        std::fprintf(stderr, "[TEMP consoletab] cannot open %s\n", name);
        return 0;
    }
    std::fprintf(out, "# [TEMP consoletab] log\n");
    std::fflush(out);
    std::fprintf(stderr, "[TEMP consoletab] logging to %s\n", name);
    return out;
}

inline std::FILE* file()
{
    static std::FILE* const out = openFile();
    return out;
}

inline bool on()
{
#if defined(BF2_TEMPCONSOLETAB_HAS_TEMPLOG)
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
    const std::time_t now = std::time(0);
    char stamp[32];
    if (const std::tm* const local = std::localtime(&now))
        if (std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", local))
            std::fprintf(out, "%s ", stamp);
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(out, format, arguments);
    va_end(arguments);
    std::fputc('\n', out);
    std::fflush(out);
}

} // namespace tempconsoletab
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPCONSOLETABLOG_H
