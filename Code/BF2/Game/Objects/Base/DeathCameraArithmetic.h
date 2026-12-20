// [INFERRED] Private placement of dedicated death-camera expressions.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#include <cfloat>
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace death_camera_arithmetic {
using namespace bf2x87;
// ELF 081E4101..081E4127: the first-frame test never stores the squared sum.
inline bool first(const Vec3& value)
{
    const Real x=wide(value.x),y=wide(value.y),z=wide(value.z);
    const Real sum=add(add(mul(x,x),mul(y,y)),mul(z,z));
    return !isNaN(sum)&&sum<=wide(0);
}
// ELF 081E4229..081E4283 / 081E4548..081E45FC / 081E46BB..081E476D.
inline Vec3 normalized(Vec3 saved,Real square)
{
    const Real epsilon=wide(FLT_EPSILON);
    const Real difference=bf2x87::abs(wide(store(sub(square,wide(1)))));
    if(quietGreater(epsilon,difference))return saved;
    if(quietGreater(epsilon,bf2x87::abs(square)))return {0,0,0};
    const Real inverse=div(wide(1),rootFloat(square)); // ELF SQRTF 081E47B4 / 081E4603 / 081E4757
    return {store(mul(wide(saved.x),inverse)),store(mul(wide(saved.y),inverse)),
            store(mul(inverse,wide(saved.z)))};
}
// ELF 081E4192..081E421C: the bias additions remain live into the norm.
inline Vec3 wanted(const Vec3& direction)
{
    const Real nx=-wide(direction.x),ny=-wide(direction.y),nz=-wide(direction.z);
    store(nx);store(ny);store(nz);
    const Real zero=mul(wide(0),wide(.3f));
    const Real x=add(nx,zero),y=add(ny,wide(.3f)),z=add(nz,zero);
    const Vec3 saved{store(x),store(y),store(z)};
    return normalized(saved,add(mul(z,z),add(mul(y,y),mul(x,x))));
}
// ELF 081E4515..081E4546: the slerp result is stored before this norm.
inline Vec3 blended(const Vec3& value)
{
    const Real x=wide(value.x),y=wide(value.y),z=wide(value.z);
    return normalized(value,add(add(mul(y,y),mul(x,x)),mul(z,z)));
}
// ELF 081E4640..081E46B3: X/Z differences stay live, Y is forced to zero.
inline Vec3 traced(const Vec3& position,const Vec3& target)
{
    const Real x=sub(wide(position.x),wide(target.x)),y=sub(wide(position.y),wide(target.y));
    const Real z=sub(wide(position.z),wide(target.z));store(y);
    const Vec3 saved{store(x),0,store(z)};
    return normalized(saved,add(mul(z,z),add(mul(x,x),mul(wide(0),wide(0)))));
}
// ELF 081E429E..081E42B4 / 081E42BA..081E42DB.
inline bool follows(float radius,float maximum)
{return quietGreater(wide(radius),mul(wide(.8f),wide(maximum)));}
inline float turn(float time,float stiffness)
{
    Real value=mul(wide(time),wide(stiffness));
    if(quietGreater(wide(0),value))return 0;
    if(quietGreater(value,wide(1)))value=wide(1);
    return store(value);
}
// ELF 081E43A2..081E440C: only the upper attachment bound is clamped.
inline Vec3 anchor(const Vec3& old,const Vec3& target,float time,float stiffness)
{
    Real factor=mul(wide(time),wide(stiffness));
    if(quietGreater(factor,wide(1)))factor=wide(1);
    const Real x=sub(wide(target.x),wide(old.x)),y=sub(wide(target.y),wide(old.y));
    const Real z=sub(wide(target.z),wide(old.z));store(x);store(y);store(z);
    const Real px=mul(x,factor),py=mul(y,factor),pz=mul(factor,z);
    store(px);store(py);store(pz);
    return {store(add(wide(old.x),px)),store(add(py,wide(old.y))),store(add(pz,wide(old.z)))};
}
struct Eye {float radius;Vec3 position;};
// ELF 081E440F..081E447C: eye products consume the live blended radius.
inline Eye eye(const Vec3& anchor,const Vec3& direction,float maximum,float previous,float turn)
{
    const Real radius=add(mul(sub(wide(1),wide(turn)),wide(previous)),mul(wide(turn),wide(maximum)));
    const Real x=mul(wide(direction.x),radius);const float saved=store(radius);
    const Real y=mul(wide(direction.y),radius),z=mul(radius,wide(direction.z));
    store(x);store(y);store(z);
    return {saved,{store(add(x,wide(anchor.x))),store(add(y,wide(anchor.y))),store(add(z,wide(anchor.z)))}};
}
// ELF 081E448B..081E44C1: FCMOVBE selects the live ground on unordered.
inline float ground(Real height,float offset,float eyeY)
{
    const Real candidate=add(height,wide(offset));
    return store(quietGreater(wide(eyeY),candidate)?wide(eyeY):candidate);
}
}}}}
#endif
