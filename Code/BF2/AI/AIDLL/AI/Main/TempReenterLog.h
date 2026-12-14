// [TEMP] [CHOSEN, not recovered] Log for the bot re-enter delay. Off unless the environment variable
// BF2_LOG_REENTER names a file ("0" is off too). "left" = a bot chose to get out, "blocked" = the
// delay kept it from picking that object again. First 20 lines per kind, then every 100th. The
// console switch openbf2.sv.debug.log lives in the engine and does not reach the AI library.
// [RETIRE-WHEN: bot-reenter-delay-verified] Remove once a 003 run shows no enter/exit loop.

#ifndef AI_AIDLL_AI_MAIN_TEMPREENTERLOG_H
#define AI_AIDLL_AI_MAIN_TEMPREENTERLOG_H

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace ai {
namespace tempreenter {

/// The open log file, or null when BF2_LOG_REENTER is unset or "0".
inline std::FILE* file()
{
    static std::FILE* out = 0;
    static bool opened = false;
    if (!opened)
    {
        opened = true;
        const char* const name = std::getenv("BF2_LOG_REENTER");
        if (name && *name && std::strcmp(name, "0") != 0)
            out = std::fopen(name, "a");
    }
    return out;
}

/// Writes one "[TEMP reenter]" line when this hit of its kind is due, with the running hit count.
inline void write(const char* kind, unsigned int& hits, unsigned int bot, unsigned int object,
                  double time, double age)
{
    ++hits;
    std::FILE* const out = file();
    if (!out || (hits > 20u && hits % 100u != 0u))
        return;
    std::fprintf(out, "[TEMP reenter] %s n=%u bot=%u obj=%u t=%.1f age=%.1f\n", kind, hits, bot, object,
                 time, age);
    std::fflush(out);
}

} // namespace tempreenter
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_TEMPREENTERLOG_H
