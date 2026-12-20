// Native dedicated proportional controller expressions.
#pragma once
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace proportional_arithmetic {
using namespace bf2x87;
// ELF 083B7FD2..083B808C. The error's fabs copy is stored; the error,
// clamped change and final value remain live through their comparisons.
inline void step(float target,float rate,int steps,float& value)
{
    const Real previous=wide(value);
    const Real error=sub(wide(target),previous);
    if (greater(wide(0.0000099999997f),bf2x87::abs(wide(store(error))))) return;
    Real change;
    if (greater(error,wide(0))) {
        const float count=static_cast<float>(steps); // CVTSI2SS, not FILD.
        change=mul(mul(wide(count),error),wide(rate));
        if (greater(change,error)) change=error;
    } else if (greater(wide(0),error)) {
        const float count=static_cast<float>(steps);
        change=mul(mul(wide(count),error),wide(rate));
        if (!greater(change,error)) change=error;
    } else return;
    const Real next=add(previous,change);
    value=store(next);
    if (greater(wide(0.000099999997f),bf2x87::abs(next))) value=0;
}
} } }
#endif
