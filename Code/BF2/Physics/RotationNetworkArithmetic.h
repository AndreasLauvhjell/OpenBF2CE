// [INFERRED] Placement for native dedicated rotational replication expressions.
#pragma once
#include "SoldierNetworkArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace rotation_network_arithmetic {
using namespace bf2x87;
// ELF 0823F258..0823F283 / 0823F4F0..0823F52A: quotient spills before
// CVTTSS2SI; CVTSI2SS rounds the integer before the live multiply/subtract.
inline float fold(float value)
{
    if (greater(wide(value),wide(180))) {
        const int turns=toIntTruncate(wide(store(div(wide(value),wide(180)))));
        return store(sub(wide(value),mul(wide(180),wide(store(wide(turns))))));
    }
    if (greater(wide(-180),wide(value))) {
        const int turns=toIntTruncate(wide(store(div(-wide(value),wide(180)))));
        return store(add(wide(value),mul(wide(180),wide(store(wide(turns))))));
    }
    return value;
}
// ELF 0823F5BB..0823F61F and repeated channels: the normalized input is
// still live at the add, clamp and truncating FISTP qword.
inline unsigned pack(float value,Real range,unsigned width)
{
    return soldier_network_arithmetic::pack(mul(add(div(wide(value),range),wide(1)),wide(.5f)),(1u<<width)-1u);
}
// ELF 0823FBE6..0823FC92 and repeated channels: quotient and magnitude
// spill; centre and the dynamic 2/max threshold stay on the x87 stack.
inline float unpack(unsigned value,unsigned width,float range,bool fixedThreshold=false)
{
    const unsigned maximum=(1u<<width)-1u;
    const float fraction=soldier_network_arithmetic::ratio(value,maximum);
    Real centre=sub(add(wide(fraction),wide(fraction)),wide(1));
    const Real threshold=fixedThreshold ? wide(3.0518044e-05f) : div(wide(2),wide(maximum));
    if (greaterEqual(threshold,bf2x87::abs(wide(store(centre))))) centre=wide(0);
    return store(mul(centre,wide(range)));
}
// ELF 08240BCF..08240D87 / 08240DE0..08240F05: the seam test uses
// stored low-high differences. Adjusted endpoints form the delta, but the
// original low endpoint, rather than its adjusted copy, is added last.
inline float interpolate(float first,float second,Real fraction)
{
    float low=first,high=second;
    if (greater(bf2x87::abs(wide(store(sub(wide(first),wide(second))))),wide(180))) {
        if (greater(wide(0),wide(low))) low=store(add(wide(low),wide(360)));
        if (greater(wide(0),wide(high))) high=store(add(wide(high),wide(360)));
    }
    return store(add(mul(sub(wide(high),wide(low)),fraction),wide(first)));
}
// ELF 08240900..08240A92: no fraction or vector intermediate spills.
inline float extrapolate(float value,float delta,Real fraction)
{ return store(add(mul(wide(delta),fraction),wide(value))); }
inline float extrapolatePair(float current,float previous,Real fraction)
{ return store(add(mul(sub(wide(current),wide(previous)),fraction),wide(current))); }
} } }
#endif
