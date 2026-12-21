// [CHOSEN, not recovered] Personal mod: the log file of the bot ladder test. The environment variable
// OPENBF2_LADDER_LOG names the file; without it nothing is written. The server image and the AI
// module each open the file in append mode and write whole lines.

#ifndef CORE_OPENBF2LADDERLOG_H
#define CORE_OPENBF2LADDERLOG_H

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace ladderlog {

inline std::FILE* file()
{
    static const char* const path = std::getenv("OPENBF2_LADDER_LOG");
    static std::FILE* const handle = (path && *path) ? std::fopen(path, "a") : 0;
    return handle;
}

// Writes one line (the newline is added) and flushes it, so a crash keeps the last line.
inline void write(const char* format, ...)
{
    std::FILE* const out = file();
    if (!out)
        return;
    char line[1024];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    std::fprintf(out, "%s\n", line);
    std::fflush(out);
}

} // namespace ladderlog
} // namespace hfe
} // namespace dice

#endif // CORE_OPENBF2LADDERLOG_H
