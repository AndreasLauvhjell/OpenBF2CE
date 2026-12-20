// Native dedicated object expressions and their observed store boundaries.
#pragma once
#include "../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate instead of 30
#include "../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace object_tick_arithmetic {
using namespace bf2x87;
// ELF 081B9564..081B956D / 081BB4B5..081BB4BE: FDIV/FSTP use x87 rounding.
inline float depotPhase(int draw)
{
    return store(div(wide(draw%tickrate::ticksPerSecond()),wide(tickrate::ticksPerSecondF())));
}
// ELF 0816EC27..0816EC46: the non-popping counter store precedes live tests.
inline Real capture(float rate,float dt,float previous,float& stored)
{
    const Real result=add(mul(wide(rate),wide(dt)),wide(previous));
    stored=store(result);
    return result;
}
// ELF 0816F525..0816F562: span, lerp and height stay live until the vector store.
inline float flagHeight(float counter,float low,float high,float height)
{
    Real t=wide(counter);
    if (greater(wide(0),t)) t=wide(0);
    else if (greater(t,wide(1))) t=wide(1);
    return store(mul(add(mul(sub(wide(high),wide(low)),t),wide(low)),wide(height)));
}
// ELF 081C0886..081C08BA: zero-extended tick loads; only the deadline is stored.
inline float targetDeadline(float delay,unsigned int emptySince)
{
    return store(add(mul(wide(delay),wide(tickrate::ticksPerSecondF())),wide(emptySince)));
}
inline bool targetExpired(unsigned int now,float deadline)
{
    return greater(wide(now),wide(deadline));
}
// ELF 082B0973..082B0990: both ranges share the unspilled flicker factor.
inline Real flickerFactor(float random,float flicker)
{
    return add(mul(sub(wide(random),wide(1)),wide(flicker)),wide(1));
}
// ELF 082B08D1..082B08F5: compute both products before either float store.
inline void scaleRanges(float& first,float& second,float intensity)
{
    const Real scale=wide(intensity);
    const Real a=mul(wide(first),scale);
    const Real b=mul(scale,wide(second));
    first=store(a);
    second=store(b);
}
// ELF 0833E93C..0833E953 / 0833E0B4..0833E0EC.
inline bool hasLook(float x,float y)
{
    return !greaterEqual(wide(FLT_EPSILON),add(bf2x87::abs(wide(x)),bf2x87::abs(wide(y))));
}
} } } }
#endif
