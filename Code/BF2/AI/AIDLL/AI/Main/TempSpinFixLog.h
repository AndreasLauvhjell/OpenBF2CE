// [TEMP] [CHOSEN, not recovered] Log for the bot spin fix (move goal straight above or below the bot).
// Off unless the environment variable BF2_LOG_SPINFIX names a file ("0" is off too). One line each
// time one of the three new rules acts: the first 20 per rule, then every 100th. The console switch
// openbf2.sv.debug.log lives in the engine and does not reach the AI library; the low line rate keeps
// the cost negligible.
// [RETIRE-WHEN: bot-spin-fix-verified] Remove once a 003 run on Strike at Karkand shows no spin.

#ifndef AI_AIDLL_AI_MAIN_TEMPSPINFIXLOG_H
#define AI_AIDLL_AI_MAIN_TEMPSPINFIXLOG_H

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace ai {
namespace tempspinfix {

/// The open log file, or null when BF2_LOG_SPINFIX is unset or "0".
inline std::FILE* file()
{
    static std::FILE* out = 0;
    static bool opened = false;
    if (!opened)
    {
        opened = true;
        const char* const name = std::getenv("BF2_LOG_SPINFIX");
        if (name && *name && std::strcmp(name, "0") != 0)
            out = std::fopen(name, "a");
    }
    return out;
}

/// Counts one hit of a rule and tells whether this hit is written (first 20, then every 100th).
inline bool count(unsigned int& hits)
{
    ++hits;
    return hits <= 20u || hits % 100u == 0u;
}

/// Writes "[TEMP spinfix] <text>" and flushes. Does nothing when the log is off.
inline void write(const char* format, ...)
{
    std::FILE* const out = file();
    if (!out)
        return;
    std::fputs("[TEMP spinfix] ", out);
    va_list args;
    va_start(args, format);
    std::vfprintf(out, format, args);
    va_end(args);
    std::fputc('\n', out);
    std::fflush(out);
}

} // namespace tempspinfix
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_TEMPSPINFIXLOG_H
