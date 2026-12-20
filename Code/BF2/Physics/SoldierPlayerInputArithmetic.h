// [INFERRED] Shared placement for native dedicated soldier input expressions.
#pragma once
#include "DragArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace soldier_player_input_arithmetic {
using namespace bf2x87;
// ELF 081A8A28..081A8A8A: compare the subtraction before its binary32 store.
inline void decay(float& value,float dt)
{
    if (greater(wide(value),wide(0))) {
        const Real remaining=sub(wide(value),wide(dt));
        value=store(remaining);
        if (greaterEqual(wide(0),remaining)) value=-1;
    }
}
// ELF 081A8D21..081A8E2F: the magnitude test uses the live signed square.
inline float axis(float value)
{
    Real v=wide(value);
    if (greater(wide(-1),v)) v=wide(-1);
    else if (greater(v,wide(1))) v=wide(1);
    const Real sign=greater(v,wide(0)) ? wide(1) : (greater(wide(0),v) ? wide(-1) : wide(0));
    const Real square=mul(mul(v,v),sign);
    const float saved=store(square);
    return greater(wide(0.001f),bf2x87::abs(square)) ? 0.0f : saved;
}
// ELF 081A9211..081A92E0 / 081A95BB..081A9657. Only the first
// direction keeps the unit-distance test extended; the later two spill that test.
inline Vec3 flattened(float x,float z,bool storedTest)
{
    Vec3 result{x,0,z};
    const Real square=add(mul(wide(z),wide(z)),add(mul(wide(x),wide(x)),wide(0)));
    Real distance=sub(square,wide(1));
    if (storedTest) distance=wide(store(distance));
    const Real epsilon=wide(0.00000011920929f);
    if (!greater(epsilon,bf2x87::abs(distance))) {
        if (!greater(epsilon,bf2x87::abs(square))) {
            const Real inverse=div(wide(1),drag_arithmetic::root(square));
            result={store(mul(wide(x),inverse)),store(mul(wide(0),inverse)),store(mul(wide(z),inverse))};
        } else result={0,0,0};
    }
    return result;
}
struct Jump { Vec3 velocity; float length; };
// ELF 081A9396..081A94A0: both projections and all three sums remain live
// through the Y/X/Z squared length. The length then spills across the speed query.
inline Jump jump(const Vec3& speed,const Vec3& forward,const Vec3& strafe,float factor)
{
    const Real f=mul(add(add(mul(wide(speed.y),wide(forward.y)),mul(wide(speed.x),wide(forward.x))),
                         mul(wide(speed.z),wide(forward.z))),wide(factor));
    const Real s=mul(add(add(mul(wide(speed.y),wide(strafe.y)),mul(wide(speed.x),wide(strafe.x))),
                         mul(wide(speed.z),wide(strafe.z))),wide(factor));
    const Real x=add(add(mul(wide(forward.x),f),wide(0)),mul(wide(strafe.x),s));
    const Real y=add(add(mul(wide(forward.y),f),wide(0)),mul(wide(strafe.y),s));
    const Real z=add(add(wide(0),mul(wide(forward.z),f)),mul(wide(strafe.z),s));
    const Real square=add(add(mul(y,y),mul(x,x)),mul(z,z));
    return {{store(x),store(y),store(z)},store(drag_arithmetic::root(square))};
}
// ELF 081A94BD..081A94FE: neither the maximum product nor its ratio spills.
inline void clipJump(Jump& value,float speed,float factor)
{
    const Real maximum=mul(wide(speed),wide(factor));
    if (greater(wide(value.length),maximum)) {
        const Real scale=div(maximum,wide(value.length));
        value.velocity={store(mul(wide(value.velocity.x),scale)),store(mul(wide(value.velocity.y),scale)),
                        store(mul(wide(value.velocity.z),scale))};
    }
}
// ELF 081A90E1..081A9186: positive wrapping stores before the negative
// loop reload; the latter's live value reaches the seat-limit comparison.
inline float facing(float current,float delta,float minimum,float maximum)
{
    Real value=add(wide(delta),wide(current));
    const float initial=store(value);
    float positive=initial;
    if (greaterEqual(value,wide(360))) {
        do { value=sub(value,wide(360)); } while (greaterEqual(value,wide(360)));
        positive=store(value);
    }
    value=wide(positive);
    while (greaterEqual(wide(-360),value)) value=add(value,wide(360));
    float result=store(value);
    if (greater(wide(minimum),value)) result=minimum;
    else if (greater(value,wide(maximum))) result=maximum;
    return result;
}
} } } }
#endif
