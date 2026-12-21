// [TEMP] [CHOSEN, not recovered] Test log for the max-players stage 1 build. Writes to stderr, which
// start-maxplayers-*-server.bat appends to its start log. On only when BF2_LOG_MAXPLAYERS is set
// and openbf2.sv.debug.log is 1 (Core/TempLog.h). Chat lines use the "[TEMP chat]" prefix so test
// steps typed in chat split the log.
// [RETIRE-WHEN: maxplayers-stage1-verified] test log only, never committed.

#ifndef CORE_MAXPLAYERSTESTLOG_H
#define CORE_MAXPLAYERSTESTLOG_H

#include "TempLog.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace dice {
namespace hfe {
namespace maxplayers_log {

inline bool enabled()
{
    static const bool env = std::getenv("BF2_LOG_MAXPLAYERS") != 0;
    return env && templog::enabled();
}

inline void writeV(const char* prefix, const char* format, va_list args)
{
    const long ms = static_cast<long>(std::clock() * 1000.0 / CLOCKS_PER_SEC);
    std::fprintf(stderr, "%s t=%ldms ", prefix, ms);
    std::vfprintf(stderr, format, args);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

inline void line(const char* format, ...)
{
    if (!enabled())
        return;
    va_list args;
    va_start(args, format);
    writeV("[TEMP maxplayers]", format, args);
    va_end(args);
}

inline void chat(const char* format, ...)
{
    if (!enabled())
        return;
    va_list args;
    va_start(args, format);
    writeV("[TEMP chat]", format, args);
    va_end(args);
}

} // namespace maxplayers_log
} // namespace hfe
} // namespace dice

#endif // CORE_MAXPLAYERSTESTLOG_H
