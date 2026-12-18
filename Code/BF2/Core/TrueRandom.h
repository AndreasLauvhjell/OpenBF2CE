// C-library random sampling. FILE symbol: TrueRandom.cpp; [INFERRED] Core placement.
#ifndef CORE_TRUERANDOM_H
#define CORE_TRUERANDOM_H

namespace dice { namespace hfe {

// [INFERRED] Namespace rather than an all-static class; no receiver is passed in the ELF.
namespace TrueRandom {
    void init();
    // Fills positive counts through between(0, 255); nonpositive counts still return true.
    bool random(unsigned char* bytes, int count);
    float random();
    // Probabilities at or below 0.00001 skip sampling; others compare inclusively.
    bool doIt(float probability);
    int between(int minimum, int maximum);
    float between(float minimum, float maximum);
}

} }
#endif
