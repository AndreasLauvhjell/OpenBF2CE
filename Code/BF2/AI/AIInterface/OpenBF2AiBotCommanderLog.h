// [TEMP] [CHOSEN, not recovered] The botcmd test log of the openbf2.sv.ai.botCommander switches,
// shared by the engine image and the AIDLL. The environment variable BF2_LOG_BOTCMD names the file;
// without it ("0" is off too) nothing is written. openbf2.sv.debug.log 0 silences it, and nothing is
// written for a team whose policy is not active, so a server with the switch off logs nothing. Each
// image opens the file in append mode and writes whole, flushed lines:
//
//   [TEMP botcmd] r=<round> tick=<server tick> rt=<round seconds> <eng|ai> <event> key=value ...
//
// [RETIRE-WHEN: bot-commander-verified] test tree only.

#ifndef AI_AIINTERFACE_OPENBF2AIBOTCOMMANDERLOG_H
#define AI_AIINTERFACE_OPENBF2AIBOTCOMMANDERLOG_H

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "OpenBF2AiBotCommanderState.h"

namespace dice {
namespace hfe {
namespace openbf2botcmdlog {

inline std::FILE* openFile()
{
    const char* const path = std::getenv("BF2_LOG_BOTCMD");
    if (!path || !*path || std::strcmp(path, "0") == 0)
        return 0;
    std::FILE* const out = std::fopen(path, "a");
    if (!out)
        std::fprintf(stderr, "[TEMP botcmd] cannot open %s\n", path);
    return out;
}

inline std::FILE* file()
{
    static std::FILE* const out = openFile();
    return out;
}

/// Writes one line with the round context (the newline is added).
inline void write(const OpenBf2AiBotCommanderState* state, const char* module,
                  const char* format, ...)
{
    if (!state || !state->log)
        return;
    std::FILE* const out = file();
    if (!out)
        return;
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    std::fprintf(out, "[TEMP botcmd] r=%d tick=%u rt=%.1f %s %s\n", state->round, state->tick,
                 state->roundTime, module, text);
    std::fflush(out);
}

/// Rate limit of one kind of line. Zero-initialized storage is a valid fresh limit.
struct Limit
{
    double       next;        // round time of the next allowed line
    unsigned int suppressed;  // lines refused since the last allowed one

    /// True when a line may be written now; refused calls are counted.
    bool allow(double now, double interval)
    {
        // The second test restarts the limit when the round clock starts over.
        if (now < next && now > next - 2.0 * interval)
        {
            ++suppressed;
            return false;
        }
        next = now + interval;
        return true;
    }

    /// The refused count, which is cleared.
    unsigned int take()
    {
        const unsigned int count = suppressed;
        suppressed = 0;
        return count;
    }
};

} // namespace openbf2botcmdlog
} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AIBOTCOMMANDERLOG_H
