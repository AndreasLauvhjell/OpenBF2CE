// Native dedicated critically damped smoothing expressions.
#pragma once
#include "../Platform/X87Compat.h"
namespace dice { namespace hfe {
// [CHOSEN, not recovered] Native return carrier for ELF 083B97AB..083B97B6.
#if DEDICATED && !defined(_MSC_VER)
using SmoothingResult=bf2x87::Real;
namespace smoothing_arithmetic {
using namespace bf2x87;
// ELF 083B9710..083B97BA: only change's threshold copy and the output
// velocity are binary32. Velocity's threshold test consumes the live result.
inline Real step(float current,float target,float* velocity,float smoothTime,float dt)
{
    Real time=wide(smoothTime);
#if defined(BF2X87_NATIVE_EXTENDED)
    // [CHOSEN, not recovered] Prevent constant folding from replacing FDIV's
    // active rounding direction when this inline carrier receives literal time.
    volatile Real loadedTime=time;
    time=loadedTime;
#endif
    const Real omega=div(wide(2),time);
    const Real x=mul(wide(dt),omega);
    const Real denominator=add(add(add(x,wide(1)),mul(mul(x,wide(0.47999999f)),x)),
        mul(mul(mul(x,wide(0.235f)),x),x));
    const Real decay=div(wide(1),denominator);
    Real change=sub(wide(current),wide(target));
    const Real epsilon=wide(0.000099999997f);
    if (greater(epsilon,bf2x87::abs(wide(store(change))))) change=wide(0);
    const Real temp=mul(add(mul(omega,change),wide(*velocity)),wide(dt));
    const Real next=mul(sub(wide(*velocity),mul(temp,omega)),decay);
    *velocity=store(next);
    if (greater(epsilon,bf2x87::abs(next))) *velocity=0;
    return add(mul(add(temp,change),decay),wide(target));
}
}
#else
using SmoothingResult=float;
#endif
} }
