// [INFERRED] Shared placement for dedicated ladder movement expressions.
#pragma once
#include "../../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace ladder_update_arithmetic {
using namespace bf2x87;
// ELF 0818BA04..0818BB18: FSTS copies leave all axis products live.
inline float climb(float position,float axis,float throttle,float direction,float speed,float dt,float modifier)
{
    Real v=mul(wide(axis),wide(throttle)); store(v);
    v=mul(v,wide(direction)); store(v);
    v=mul(v,wide(speed)); store(v);
    v=mul(v,wide(dt)); store(v);
    v=mul(v,wide(30)); store(v);
    v=mul(v,wide(modifier)); store(v);
    return store(add(v,wide(position)));
}
// ELF 0818BB36..0818BBB4: multiply the axis by the constant before force.
inline float force(float position,float axis,float value,float scale=1.0f)
{
    Real v=mul(wide(0.00050000002f),wide(axis)); store(v);
    v=mul(v,wide(value)); store(v);
    v=mul(v,wide(scale)); store(v);   // [CHOSEN, not recovered] 30 / rate; 1.0f at 30 Hz
    return store(add(v,wide(position)));
}
// ELF 0818BBBA..0818BBE6 / 0818BD37..0818BD6E: compare before narrowing.
inline float decay(float value,float scale=1.0f)
{
    if (greater(wide(value),wide(0))) {
        const Real next=sub(wide(value),wide(5.0f*scale));
        const float saved=store(next);
        return greater(wide(1),next) ? 0.0f : saved;
    }
    if (greater(wide(0),wide(value))) {
        const Real next=add(wide(value),wide(5.0f*scale));
        const float saved=store(next);
        return greater(next,wide(-1)) ? 0.0f : saved;
    }
    return value;
}
} } } }
#endif
