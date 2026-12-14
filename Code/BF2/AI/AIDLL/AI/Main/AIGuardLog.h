// [CHOSEN, not recovered] Report line for the AIDLL crash guards. Retail uses these values unchecked.
// A guard that skips silently would hide the root cause, so each guard that fires appends one line
// to <mod>/Logs/plsfix.log: time, map, guard site, what was missing, a value (a handle or an index,
// or -1), the bot and a world position when known, the hit count and the callers (from=, Windows
// only). Each site reports its first 5 hits, then hits 100, 1000, 10000 and so on (each power of
// ten), so a guard that fires every frame stays readable; the counters live as long as the AI
// library, which the engine loads for each level. stderr gets one short "[guard]" line at a site's
// first hit, and the whole line when the file cannot be written.
// docs/retail-fixes.md: "The AI library survives missing objects and out-of-range lookups".

#ifndef AI_AIDLL_AI_MAIN_AIGUARDLOG_H
#define AI_AIDLL_AI_MAIN_AIGUARDLOG_H

#include <cstdio>
#include "../../../../Core/ServerStats.h"   // [TEMP] 004 performance counters
#include <cstring>
#include <string>

#include "../AIBot/BotMain.h"

namespace dice {
namespace hfe {

namespace Math {
struct Vec3;
} // namespace Math

namespace ai {
namespace guardlog {

// Counts the hit; true when this hit is reported: the first 5, then hits 100, 1000, 10000 and so on.
inline bool count(unsigned int& hits)
{
    ++hits;
    ::dice::hfe::serverstats::note(::dice::hfe::serverstats::AiGuardHit);   // [TEMP]
    if (hits <= 5)
        return true;
    unsigned int step = 100;
    while (step < hits && step <= 0xFFFFFFFFu / 10)
        step *= 10;
    return hits == step;
}

// Writes one report. `bot` and `position` may be 0. On Windows the line ends with up to 8
// callers of the guard function (from=), as "name+0xoff" when symbols load, else "module+0xoff".
// Only reported hits pay for it. A file that cannot be written never stops the game. AIGuardLog.cpp.
void report(const char* site, const char* what, Bot* bot, long long value, unsigned int hits,
            const ::dice::hfe::Math::Vec3* position = 0);

} // namespace guardlog
} // namespace ai
} // namespace hfe
} // namespace dice

// One counter per guard site. `bot` may be 0; `value` is a handle, an index or -1.
#define BF2_AI_GUARD(site, what, bot, value)                                                       \
    do                                                                                             \
    {                                                                                              \
        static unsigned int bf2AiGuardHits = 0;                                                    \
        if (::dice::hfe::ai::guardlog::count(bf2AiGuardHits))                                      \
            ::dice::hfe::ai::guardlog::report(site, what, bot,                                     \
                                              static_cast<long long>(value), bf2AiGuardHits);      \
    }                                                                                              \
    while (false)

// BF2_AI_GUARD with the world position of the failed lookup.
#define BF2_AI_GUARD_AT(site, what, bot, value, position)                                          \
    do                                                                                             \
    {                                                                                              \
        static unsigned int bf2AiGuardHits = 0;                                                    \
        if (::dice::hfe::ai::guardlog::count(bf2AiGuardHits))                                      \
            ::dice::hfe::ai::guardlog::report(site, what, bot, static_cast<long long>(value),      \
                                              bf2AiGuardHits, &(position));                        \
    }                                                                                              \
    while (false)

#endif // AI_AIDLL_AI_MAIN_AIGUARDLOG_H
