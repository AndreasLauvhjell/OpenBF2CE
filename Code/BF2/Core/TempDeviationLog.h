// [TEMP] [CHOSEN, not recovered] Log for visible deviation (openbf2.sv.deviation.*).
//
// Off unless the environment variable BF2_LOG_DEVIATION names the log file. The file stops at 5 MB.
// openbf2(.sv).debug.log 0 also silences it. Lines: one per human shot (fire part of the deviation and the
// kick it drew), one per 15 sway ticks (wanted and current amplitude), and the settings a client received.
//
// [RETIRE-WHEN: visible-deviation-verified] test tree only.

#ifndef CORE_TEMPDEVIATIONLOG_H
#define CORE_TEMPDEVIATIONLOG_H

#include "TempLog.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace tempdeviation {

inline std::FILE* openFile()
{
    const char* const path = std::getenv("BF2_LOG_DEVIATION");
    if (!path || !*path)
        return 0;
    std::FILE* const file = std::fopen(path, "a");
    if (!file)
        std::fprintf(stderr, "[TEMP deviation] cannot open %s\n", path);
    return file;
}

inline std::FILE* log()
{
    static std::FILE* const file = openFile();
    if (!file || !templog::enabled() || std::ftell(file) >= 5L * 1024L * 1024L)
        return 0;
    return file;
}

inline void line(const char* format, ...)
{
    std::FILE* const file = log();
    if (!file)
        return;
    std::fputs("[TEMP deviation] ", file);
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(file, format, arguments);
    va_end(arguments);
    std::fputc('\n', file);
    std::fflush(file);
}

} // namespace tempdeviation
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPDEVIATIONLOG_H
