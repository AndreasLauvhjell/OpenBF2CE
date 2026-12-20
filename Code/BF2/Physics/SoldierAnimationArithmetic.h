// [INFERRED] Shared placement for dedicated soldier animation expressions.
#pragma once
#include "../Platform/X87Compat.h"
#include "../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace soldier_animation_arithmetic {
using namespace bf2x87;
// ELF 081AAB00..081AAB73 / 081AAB76..081AABFD: all FST temporaries retain live copies.
inline float blend(Real target,float previous,Real factor)
{ return store(add(mul(sub(target,wide(previous)),factor),wide(previous))); }
// ELF 081B74C1..081B74E4: Y/X/Z live dot; SETA chooses front only for ordered negative.
inline bool hitFromFront(const float* forward,const Vec3& hit)
{
    const Real dot=add(add(mul(wide(forward[1]),wide(hit.y)),mul(wide(forward[0]),wide(hit.x))),
                       mul(wide(forward[2]),wide(hit.z)));
    return greater(wide(0),dot);
}
// ELF 081B4D18..081B4D84: JB includes unordered in each magnitude gate.
inline bool driven(float value) { return !greaterEqual(wide(0.001f),bf2x87::abs(wide(value))); }
// ELF 081B4D60..081B4DC8: midpoint, offset, span, ratio and sum stay live.
inline float accumulatedRotation(float current,float low,float high,float sum)
{
    Real value;
    if (driven(low)||driven(high)) {
        const Real mid=add(mul(sub(wide(high),wide(low)),wide(0.5f)),wide(low));
        const Real offset=sub(wide(current),mid);
        const Real span=greater(wide(0),offset) ? sub(mid,wide(low)) : sub(wide(high),mid);
        value=div(offset,bf2x87::abs(span));
    } else value=div(wide(current),wide(180));
    return store(add(value,wide(sum)));
}
} } } }
#endif
