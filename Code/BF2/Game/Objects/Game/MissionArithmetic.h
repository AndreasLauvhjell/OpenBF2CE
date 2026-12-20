// [INFERRED] Shared placement for the dedicated ELF remote-mission arithmetic.
#pragma once
#include "../../../Physics/DragArithmetic.h"
#include "../../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace mission_arithmetic {
using namespace bf2x87;
// ELF 081CB36C..081CB434 and 081CB612..081CB6DD: dot spills before either root;
// the first root spills only on the second root's library fallback.
inline Real angle(float a0,float a1,float b0,float b1,bool storedResult=false)
{
    const float dot=store(add(mul(wide(b0),wide(a0)),mul(wide(b1),wide(a1))));
    const Real sqA=add(mul(wide(a1),wide(a1)),mul(wide(a0),wide(a0)));
    Real rootA=drag_arithmetic::root(sqA);
    const Real sqB=add(mul(wide(b0),wide(b0)),mul(wide(b1),wide(b1)));
    Real rootB=squareRoot(sqB);
    if (isNaN(rootB)) {
        rootA=wide(store(rootA));
        rootB=wide(::sqrtf(store(sqB)));
    }
    const Real denominator=mul(rootA,rootB);
    if (denominator==wide(0)) return 0;
    Real cosine=div(wide(dot),denominator);
    if (greater(cosine,wide(1))) return 0;
    if (greater(wide(-1),cosine)) cosine=wide(-1);
    // updateMission stores the result immediately; initMission takes FABS live.
    if (storedResult) return wide(bf2x87::libAcosfStored(store(cosine))); // ELF calls 081CB6D8
    return bf2x87::libAcosf(store(cosine)); // ELF calls 081CB434
}
// ELF 081CB2EB..081CB34B: compare the live sum, including unordered's false result.
inline bool positiveSide(float fixed,float rotation,float hostRotation,float hostFixed)
{ return greater(add(mul(-wide(fixed),wide(hostRotation)),mul(wide(rotation),wide(hostFixed))),wide(0)); }
// ELF 081CB6F0..081CB726: no store between wrapping and the previous-angle test.
inline Real wrapped(float angle,float pi,float negativePi)
{
    Real value=wide(angle);
    if (greater(value,wide(pi))) value=sub(value,wide(pi));
    if (greater(wide(negativePi),value)) value=add(value,wide(pi));
    return bf2x87::abs(value);
}
// ELF 081CB85F..081CB88C: CVTSI2SS signed direction, then two unspilled multiplies.
inline float step(int direction,float radians)
{ return store(mul(mul(wide(static_cast<float>(direction)),wide(radians)),wide(57.295776f))); }
} } } }
#endif
