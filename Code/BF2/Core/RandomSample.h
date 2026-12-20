// [INFERRED] Shared declarations for the distribution samplers' native carriers.
#ifndef CORE_RANDOMSAMPLE_H
#define CORE_RANDOMSAMPLE_H
#include "Random.h"
#include "../Platform/X87Compat.h"

namespace dice { namespace hfe {
#if DEDICATED
// [CHOSEN, not recovered] Native carrier names for values held in ST(0).
// Random::getNormal retains its public float signature and shares this body's cache.
using RandomSample = bf2x87::Real;
bf2x87::Real randomNormalExtended(Random& random);
inline RandomSample normalSample(Random& random, float value, float variation)
{
    // ELF 0x082845A6..0x082845AE: distribution multiply/add before any
    // store of the normal sample; callers retain their later spill points.
    return bf2x87::add(bf2x87::mul(randomNormalExtended(random), bf2x87::wide(variation)),
                       bf2x87::wide(value));
}
#else
using RandomSample = float;
inline RandomSample normalSample(Random& random, float value, float variation)
{
    return value + random.getNormal() * variation;
}
#endif
} }
#endif
