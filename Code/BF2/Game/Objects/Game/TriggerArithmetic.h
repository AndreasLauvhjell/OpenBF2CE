// Native dedicated trigger expressions and their observed store boundaries.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace trigger_arithmetic {
using namespace bf2x87;
// ELF 081C20AA..081C20E7: component stores do not pop the live differences.
inline Real distance(const Vec3& position,const Vec3& point)
{
    const Real x=sub(wide(position.x),wide(point.x));
    const Real y=sub(wide(position.y),wide(point.y));
    const Real z=sub(wide(position.z),wide(point.z));
    (void)store(x);const Real xx=mul(x,x);
    (void)store(y);const Real yy=mul(y,y);
    (void)store(z);const Real zz=mul(z,z);
    return rootFloat(add(zz,add(yy,xx)));
}
// ELF 081C22F2..081C231C: the root stays live through the threshold comparison.
inline Real speed(const Vec3& value)
{
    return rootFloat(add(add(mul(wide(value.x),wide(value.x)),
        mul(wide(value.y),wide(value.y))),mul(wide(value.z),wide(value.z))));
}
// ELF 081C2267..081C227E: each operand and then the product are stored as float.
inline float elapsed(float ticks,double tickTime)
{
    const float step=store(wide(tickTime));
    return store(mul(wide(ticks),wide(step)));
}
// ELF 081C244D..081C24B7: elapsed and the probability base stay live until
// powf's arguments; its live result is subtracted before the final float store.
inline float chance(float ticks,double tickTime,float probability,float average)
{
    Real duration=mul(wide(store(wide(tickTime))),wide(ticks));
    Real denominator=wide(average);
    if(greater(wide(1),denominator))denominator=wide(1);
    const Real base=sub(wide(1),div(wide(probability),denominator));
    if(greater(wide(0),duration))duration=wide(0);
    else if(greater(duration,wide(100)))duration=wide(100);
    const float storedBase=store(base);
    const float exponent=store(duration);
    return store(sub(wide(1),libPowf(storedBase,exponent))); // ELF calls 081C24A2
}
} } } }
#endif
