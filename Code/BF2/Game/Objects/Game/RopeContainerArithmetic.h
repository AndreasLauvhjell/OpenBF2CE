// [INFERRED] Dedicated rope-container movement expressions.
#pragma once
#include "TraversalArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rope_container_arithmetic {
using namespace bf2x87;
// ELF 0817EBF3..0817EC19 / 0817EC80..0817ECAA: clamp live results.
inline float animationStep(float value,float dt,bool down)
{
    const Real next=down ? add(mul(wide(3),wide(dt)),wide(value)) : sub(wide(value),wide(dt));
    const float saved=store(next);
    if (down) return greater(next,wide(8)) ? 8.0f : saved;
    return greater(wide(0),next) ? 0.0f : saved;
}
// ELF 0817EE1D..0817EE6A: only direction conversion rounds to binary32.
inline float progress(float value,Real step,float rate,float scale,int direction,bool up)
{
    const Real speed=mul(wide(rate),wide(scale));
    const Real sign=wide(static_cast<float>(direction));
    const Real delta=up ? mul(mul(step,speed),sign) : mul(speed,sign);
    return store(up ? add(delta,wide(value)) : sub(wide(value),delta));
}
// ELF 0817EECC..0817EF31: differences and scaled lanes remain live.
inline Vec3 point(const Vec3& a,const Vec3& b,float progress)
{
    const Real x=sub(wide(b.x),wide(a.x)),y=sub(wide(b.y),wide(a.y)),z=sub(wide(b.z),wide(a.z));
    store(x); store(y); store(z);
    const Real px=mul(x,wide(progress)),py=mul(y,wide(progress)),pz=mul(wide(progress),z);
    store(px); store(py); store(pz);
    return {store(add(px,wide(a.x))),store(add(py,wide(a.y))),store(add(pz,wide(a.z)))};
}
// ELF 0817F00C..0817F044: double the live link-height product.
inline float raised(float y,float length,float angle)
{
    const Real height=mul(wide(length),wide(angle));
    return store(add(wide(y),add(height,height)));
}
} } } }
#endif
