// Native dedicated carriers for the rotational bundle's ia-32 arithmetic.
#pragma once
#include "DragArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rotation_arithmetic {
using namespace bf2x87;
// ELF 081E9D57..081E9D7D / 081E9FA7..081E9FCD / 081EA306..081EA324.
inline Real squared(const Vec3& v)
{ return add(add(mul(wide(v.x),wide(v.x)),mul(wide(v.y),wide(v.y))),mul(wide(v.z),wide(v.z))); }
// ELF 081EB422..081EB48F: absolute sums stay live through their squares.
inline Real coastingSquared(const Vec3& continuous,const Vec3& speed)
{
    const Real x=add(bf2x87::abs(wide(continuous.x)),bf2x87::abs(wide(speed.x)));
    const Real y=add(bf2x87::abs(wide(speed.y)),bf2x87::abs(wide(continuous.y)));
    const Real z=add(bf2x87::abs(wide(continuous.z)),bf2x87::abs(wide(speed.z)));
    return add(add(mul(y,y),mul(x,x)),mul(z,z));
}
// ELF 081EB18D..081EB1B7: each partial sum is spilled before the next product.
inline float storedDot(const float* a,const float* b)
{
    float result=store(mul(wide(a[0]),wide(b[0])));
    result=store(add(mul(wide(a[1]),wide(b[1])),wide(result)));
    return store(add(mul(wide(a[2]),wide(b[2])),wide(result)));
}
// ELF 081EB1DD..081EB1F2 and 081EBAC4..081EBBA0: live three-product sum.
inline Real dot(const float* a,const float* b)
{ return add(add(mul(wide(a[1]),wide(b[1])),mul(wide(a[0]),wide(b[0]))),mul(wide(a[2]),wide(b[2]))); }
// ELF 081EBBB0..081EBBD9: only the final value is stored, after clipping.
inline float regulated(float acceleration,float perSecond,float speed,float scale)
{
    Real value=mul(add(mul(wide(acceleration),wide(perSecond)),wide(speed)),wide(scale));
    if (greater(wide(-1),value)) value=wide(-1);
    return store(!greater(value,wide(1)) ? value : wide(1));
}
// ELF 081EAD71..081EADDF: X tests its float copy; Y and Z test live differences.
inline bool unchanged(const Vec3& current,const Vec3& previous)
{
    return greaterEqual(wide(0.00000011920929f),bf2x87::abs(wide(store(sub(wide(current.x),wide(previous.x))))))
        && greaterEqual(wide(0.00000011920929f),bf2x87::abs(sub(wide(current.y),wide(previous.y))))
        && greaterEqual(wide(0.00000011920929f),bf2x87::abs(sub(wide(current.z),wide(previous.z))));
}
} } } }
#endif
