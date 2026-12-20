// [INFERRED] Private placement of the dedicated moving-target arithmetic.
#pragma once
#include "TraversalArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace trigger_target_arithmetic {
using namespace bf2x87;
// ELF 081C79CF..081C7AB8 / 081C7B7D..081C7C39: retain the differences
// through the norm, publishing their copies before the root fallback.
inline void activate(Vec3& direction,const Vec3& finish,const Vec3& current)
{
    const Real x=sub(wide(finish.x),wide(current.x)),y=sub(wide(finish.y),wide(current.y));
    const Real z=sub(wide(finish.z),wide(current.z));
    direction.x=store(x);const Real xx=mul(x,x);
    direction.y=store(y);const Real yy=mul(y,y);
    direction.z=store(z);const Real zz=mul(z,z);
    const Real squared=add(zz,add(yy,xx));
    const float difference=store(sub(squared,wide(1)));
    if(quietGreater(wide(0x1p-23f),bf2x87::abs(wide(difference))))return;
    if(quietGreater(wide(0x1p-23f),bf2x87::abs(squared))){direction={0,0,0};return;}
    const Real inverse=div(wide(1),rootFloat(squared)); // ELF SQRTF 081C7AC2 / 081C7C34
    direction.x=store(mul(wide(direction.x),inverse));
    direction.y=store(mul(wide(direction.y),inverse));
    direction.z=store(mul(inverse,wide(direction.z)));
}
// ELF 081C7390..081C73A7 / 081C78CE..081C78E5: test the live delay.
inline bool advanceDelay(float& delay,float delta)
{
    const Real left=sub(wide(delay),wide(delta));
    const bool ready=ordered(wide(0),left) && wide(0)>=left;
    delay=store(left);return ready;
}
struct Movement {Vec3 position;bool finished;};
// ELF 081C745A..081C7615: the timestep product feeds stored step lanes;
// remaining-distance differences remain live through their root.
inline Movement translate(const Vec3& current,const Vec3& finish,const Vec3& direction,float delta,float speed)
{
    const Real distance=mul(wide(delta),wide(speed));
    const Real x=sub(wide(finish.x),wide(current.x)),y=sub(wide(finish.y),wide(current.y));
    const Real z=sub(wide(finish.z),wide(current.z));
    store(x);const Real xx=mul(x,x);store(y);const Real yy=mul(y,y);store(z);const Real zz=mul(z,z);
    const Real sum=add(zz,add(yy,xx));
    const Real sx=mul(distance,wide(direction.x)),sy=mul(distance,wide(direction.y)),sz=mul(distance,wide(direction.z));
    Vec3 step;step.x=store(sx);
    Real remaining=squareRoot(sum);
    step.y=store(sy);step.z=store(sz);
    if(isNaN(remaining))remaining=wide(std::sqrt(store(sum))); // ELF SQRTF 081C7610
    const Real stepSquared=add(add(mul(wide(step.x),wide(step.x)),mul(wide(step.y),wide(step.y))),mul(wide(step.z),wide(step.z)));
    Real length=squareRoot(stepSquared);
    if(isNaN(length)){
        remaining=wide(store(remaining)); // ELF 081C75F0, before the step-root call
        length=wide(std::sqrt(store(stepSquared))); // ELF SQRTF 081C75F9
    }
    // JB accepts both ordered-less and unordered at 081C7537.
    if(!ordered(length,remaining) || length<remaining)
        return {{store(add(wide(step.x),wide(current.x))),store(add(wide(step.y),wide(current.y))),store(add(wide(step.z),wide(current.z)))},false};
    return {finish,true};
}
// ELF 081C765D..081C768B: compare the live positive-wrap candidate,
// reload its float store before the negative-wrap test.
inline float rotate(float value,float direction,float speed,float delta)
{
    const Real next=add(mul(mul(wide(direction),wide(speed)),wide(delta)),wide(value));
    float result=store(next);
    if(quietGreater(next,wide(360)))result=store(sub(next,wide(360)));
    if(quietGreater(wide(-360),wide(result)))result=store(add(wide(result),wide(360)));
    return result;
}
// ELF 081C785B..081C7873: the timestep copy does not narrow its comparison.
inline bool rotationFinished(const Vec3& current,const Vec3& finish,float delta,float speed)
{
    const Real x=sub(wide(finish.x),wide(current.x)),y=sub(wide(finish.y),wide(current.y));
    const Real z=sub(wide(finish.z),wide(current.z));
    store(x);const Real xx=mul(x,x);store(y);const Real yy=mul(y,y);store(z);const Real zz=mul(z,z);
    const Real distance=bf2x87::abs(rootFloat(add(zz,add(yy,xx)))); // ELF SQRTF 081C788A
    const Real threshold=mul(wide(delta),wide(speed));store(threshold);
    return ordered(threshold,distance) && threshold>=distance;
}
}}}}
#endif
