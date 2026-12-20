// [TEMP] [CHOSEN, not recovered] Unsupported evaluator inputs must diagnose and return.
#include "../../BF2/Platform/X87Transcendental.h"
#include <cstdio>
#include <initializer_list>

int main()
{
    using namespace bf2x87::transcendental;
    Work work;
    const Ext two = fromFloat(2.0f);
    // F2XM1 outside [-1,1]: the nearest supported endpoint's value.
    if (evaluate(Op::Exp2Minus1, {two, {}}, &work).value != fromFloat(1.0f)
        || evaluate(Op::Exp2Minus1, {two.negative(), {}}, &work).value != fromFloat(-0.5f)
        // An unknown operation: quiet invalid.
        || !evaluate(static_cast<Op>(999), {two, {}}, &work).value.nan()
        || work.calls != 3 || work.uncertified != 3)
        return 1;
    // FYL2XP1 far outside its domain fails the table bound at Q112 and again at Q240:
    // no computed centre exists, so quiet invalid, counted as uncertified after the wider step.
    Work bound;
    if (!evaluate(Op::Log2Plus1Product, {fromFloat(0.9f), fromFloat(1.0f)}, &bound).value.nan()
        || bound.calls != 1 || bound.wider != 1 || bound.uncertified != 1)
        return 1;
    // Log bound: occurrences 1..8, then powers of two only.
    for (std::uint64_t n : {1ULL, 8ULL, 16ULL, 1024ULL, 1ULL << 40})
        if (!domainFallbackReported(n)) return 1;
    for (std::uint64_t n : {0ULL, 9ULL, 12ULL, 17ULL, 1000ULL, (1ULL << 40) + 1})
        if (domainFallbackReported(n)) return 1;
    const std::uint64_t before = domainFallbacks();
    for (int i = 0; i < 40; ++i) evaluate(Op::Exp2Minus1, {two, {}}, &work);
    if (domainFallbacks() != before + 40 || work.uncertified != 43) return 1;
    std::puts("evaluator domain fallback: 4 diagnosed cases, counters retained, log bounded");
}
