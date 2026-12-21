// [TEMP] [CHOSEN, not recovered] [RETIRE-WHEN: RW-nametag-sdf-verdict]
// Own log file for the SDF name tags. Off unless BF2_LOG_NAMETAGSDF names a file.
// Remove when the SDF name tags have been judged in a test run (the file, its includes and the calls).
#ifndef GEOM_NAMETAGSDFLOG_H
#define GEOM_NAMETAGSDFLOG_H

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace nametagsdflog {

inline std::FILE* nametagSdfLogFile()
{
    static std::FILE* file = 0;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        const char* const path = std::getenv("BF2_LOG_NAMETAGSDF");
        if (path && *path)
            file = std::fopen(path, "a");
    }
    return file;
}

inline void nametagSdfLog(const char* format, ...)
{
    std::FILE* const file = nametagSdfLogFile();
    if (!file)
        return;
    std::va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fflush(file);
}

} // namespace nametagsdflog

#endif // GEOM_NAMETAGSDFLOG_H
