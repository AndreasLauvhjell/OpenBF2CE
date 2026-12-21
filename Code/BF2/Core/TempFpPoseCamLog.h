// [TEMP] [CHOSEN, not recovered] Pose camera log: start and end of every timed pose change of a human
// soldier, with heights, measured time and call rate. Read-only: it changes no game state.
//
// Off unless BF2_LOG_FPPOSECAM names a file ("0" is off too). openbf2.debug.log 0 silences it when
// Core/TempLog.h is present. Every line is flushed, starts with the wall clock in microseconds and
// carries the prefix "[TEMP fpposecam]". Stops after 20000 lines.
//
// [RETIRE-WHEN: fp-pose-camera-verified] test tree only.

#ifndef CORE_TEMPFPPOSECAMLOG_H
#define CORE_TEMPFPPOSECAMLOG_H

#if defined(__has_include)
#if __has_include("TempLog.h")
#include "TempLog.h"
#define BF2_TEMPFPPOSECAM_HAS_TEMPLOG 1
#endif
#endif

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace tempfpposecam {

inline std::FILE* openFile()
{
    const char* const name = std::getenv("BF2_LOG_FPPOSECAM");
    if (!name || !*name || std::strcmp(name, "0") == 0)
        return 0;
    std::FILE* const out = std::fopen(name, "a");
    if (!out)
    {
        std::fprintf(stderr, "[TEMP fpposecam] cannot open %s\n", name);
        return 0;
    }
    std::fprintf(out, "# [TEMP fpposecam] log. us = wall clock in microseconds\n");
    std::fflush(out);
    std::fprintf(stderr, "[TEMP fpposecam] logging to %s\n", name);
    return out;
}

inline std::FILE* file()
{
    static std::FILE* const out = openFile();
    return out;
}

inline bool on()
{
#if defined(BF2_TEMPFPPOSECAM_HAS_TEMPLOG)
    if (!templog::enabled())
        return false;
#endif
    return file() != 0;
}

// Call only after on() answered true.
inline void write(const char* format, ...)
{
    std::FILE* const out = file();
    static int lines = 0;
    if (!out || lines >= 20000)
        return;
    ++lines;
    const long long us = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    std::fprintf(out, "us=%lld [TEMP fpposecam] ", us);
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(out, format, arguments);
    va_end(arguments);
#if DEDICATED
    std::fputs(" side=server\n", out);
#else
    std::fputs(" side=client\n", out);
#endif
    std::fflush(out);
}

} // namespace tempfpposecam
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPFPPOSECAMLOG_H
