// Update-time comparisons at the strategic scheduling boundary.
#ifndef BF2_AI_TIMERARITHMETIC_H
#define BF2_AI_TIMERARITHMETIC_H
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
namespace dice { namespace hfe { namespace ai {
inline bool strategicBudgetExceeded(UpdateTimeScalar now, double start, double budget)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 00327F62..00327F7A and the repeated SAI::update comparison sites.
    return bf2x87::wide(now) - bf2x87::wide(start)
        > bf2x87::wide(budget) * bf2x87::wide(0.95);
#else
    return now - start > budget * 0.95;
#endif
}
}}}
#endif
