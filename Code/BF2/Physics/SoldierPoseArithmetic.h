// [INFERRED] Shared placement for native dedicated soldier pose expressions.
#pragma once
#include "SoldierArithmetic.h"
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace soldier_pose_arithmetic {
using namespace bf2x87;
inline Real unit(Real value)
{
    if (greater(wide(-1),value)) return wide(-1);
    return greater(value,wide(1)) ? wide(1) : value;
}
// ELF 081B2756..081B2834: Y/X/Z dot, binary32 ASINF argument and angle store.
inline float lookAngle(const float* mine,const float* camera,bool yaw)
{
    const Real dot=add(add(mul(wide(mine[1]),wide(camera[1])),mul(wide(mine[0]),wide(camera[0]))),
                       mul(wide(mine[2]),wide(camera[2])));
    const float argument=store(unit(unit(dot)));
    // ELF 081B27FC spills the yaw sample before changing its sign. The pitch
    // sample at 081B279F stays live through its degree multiplication.
    const Real angle=yaw ? -wide(bf2x87::libAsinfStored(argument)) : bf2x87::libAsinf(argument); // ELF calls 081B279F / 081B27FC
    return store(mul(angle,wide(-57.295776f)));
}
// ELF 081B287B..081B28C2: retain the selected settle value for its zero test.
inline bool settle(float& value,float dt)
{
    Real next=sub(wide(value),wide(dt));
    if (greater(wide(0),next)) next=wide(0);
    else if (greater(next,wide(value))) next=wide(value);
    value=store(next);
    return next==wide(0);
}
// ELF 081B28E7..081B299E / 081B3AA7..081B3AF1. Rate spills, then
// the selected step remains live until both the field and head-yaw stores.
inline float head(float& current,float goal,float dt,float factor)
{
    const Real target=wide(goal),before=wide(current);
    const float rate=store(mul(bf2x87::abs(sub(before,target)),wide(factor)));
    Real next=before;
    if (greater(before,target)) {
        const Real step=sub(before,mul(wide(rate),wide(dt)));
        next=greater(target,step) ? target : (greater(step,wide(80)) ? wide(80) : step);
        current=store(next);
    } else if (greater(target,before)) {
        const Real step=add(mul(wide(rate),wide(dt)),before);
        next=greater(wide(-80),step) ? wide(-80) : (greater(step,target) ? target : step);
        current=store(next);
    }
    if (greater(wide(0.001f),bf2x87::abs(wide(store(next))))) current=0,next=wide(0);
    return store(next);
}
// ELF 081B356A..081B3601 / 081B3762..081B37FF: same associations as
// the adjoining affine position, without its translation additions.
inline Vec3 direction(const float* m,const Vec3& p)
{
    return {store(add(add(mul(wide(m[4]),wide(p.y)),mul(wide(m[0]),wide(p.x))),mul(wide(m[8]),wide(p.z)))),
        store(add(mul(wide(m[9]),wide(p.z)),add(mul(wide(m[5]),wide(p.y)),mul(wide(m[1]),wide(p.x))))),
        store(add(mul(wide(p.z),wide(m[10])),add(mul(wide(p.x),wide(m[2])),mul(wide(p.y),wide(m[6])))))};
}
// ELF 081B3F7D..081B404B / 081B53D1..081B54CB: compare the live
// differences after publishing their float copies.
inline Vec3 tangentAdjusted(const Vec3& speed,const Vec3& tangent)
{
    const Real epsilon=wide(0.00000011920929f);
    if (greaterEqual(epsilon,bf2x87::abs(wide(tangent.x)))
        && greaterEqual(epsilon,bf2x87::abs(wide(tangent.y)))
        && greaterEqual(epsilon,bf2x87::abs(wide(tangent.z)))) return speed;
    const Real x=sub(wide(speed.x),wide(tangent.x)),y=sub(wide(speed.y),wide(tangent.y)),z=sub(wide(speed.z),wide(tangent.z));
    const Real square=add(add(mul(y,y),mul(x,x)),mul(z,z));
    if (greater(wide(0.48999998f),square)) return {0,0,0};
    return {store(x),store(y),store(z)};
}
// ELF 081B4070..081B411B: the side step and first Y displacement remain live.
inline void moveSpring(Vec3& displacement,const Vec3& speed,const float* m,const Vec3& scale,float dt)
{
    const Real side=mul(mul(add(add(mul(wide(speed.y),wide(m[1])),mul(wide(speed.x),wide(m[0]))),
        mul(wide(speed.z),wide(m[2]))),wide(dt)),wide(scale.x));
    const Real forward=mul(mul(add(add(mul(wide(speed.y),wide(m[9])),mul(wide(speed.x),wide(m[8]))),
        mul(wide(speed.z),wide(m[10]))),wide(dt)),wide(scale.z));
    const Real vertical=mul(mul(add(mul(wide(speed.z),wide(m[6])),add(mul(wide(speed.y),wide(m[5])),
        mul(wide(speed.x),wide(m[4])))),wide(dt)),wide(scale.y));
    displacement.x=store(add(wide(displacement.x),side));
    const Real y=add(sub(mul(bf2x87::abs(side),wide(-0.30000001f)),forward),wide(displacement.y));
    displacement.y=store(y);
    displacement.y=store(add(y,vertical));
}
// ELF 081B4493..081B45AA: X damping tests/reciprocates its live product;
// Y and Z reload their stored products. The zoom ratio never spills.
inline Vec3 zoomAmplitude(const Vec3& amplitude,const Vec3& damping,float factor,float fov,float camera,float weapon)
{
    const Real zoom=sub(wide(1),div(sub(wide(fov),wide(weapon)),sub(wide(camera),wide(weapon))));
    const Real unzoomed=sub(wide(1),zoom);
    const Real x=mul(wide(factor),wide(damping.x));
    const float y=store(mul(wide(damping.y),wide(factor))),z=store(mul(wide(factor),wide(damping.z)));
    const float dx=greater(x,wide(0)) ? store(div(wide(1),x)) : 0;
    const float dy=greater(wide(y),wide(0)) ? store(div(wide(1),wide(y))) : 0;
    const float dz=greater(wide(z),wide(0)) ? store(div(wide(1),wide(z))) : 0;
    return {store(add(mul(mul(wide(amplitude.x),zoom),wide(dx)),mul(unzoomed,wide(amplitude.x)))),
        store(add(mul(unzoomed,wide(amplitude.y)),mul(mul(wide(amplitude.y),zoom),wide(dy)))),
        store(add(mul(unzoomed,wide(amplitude.z)),mul(mul(wide(amplitude.z),zoom),wide(dz))))};
}
// ELF 081B43A1..081B445E: offset products remain live through all matrix sums.
inline void offsetSpring(float* root,const float* camera,const Vec3& amplitude,const Vec3& displacement)
{
    const Real x=mul(wide(amplitude.x),wide(displacement.x));
    const Real y=mul(wide(amplitude.y),wide(displacement.y));
    const Real z=mul(wide(amplitude.z),wide(displacement.z));
    root[12]=store(add(add(add(mul(wide(camera[4]),y),mul(wide(camera[0]),x)),mul(wide(camera[8]),z)),wide(root[12])));
    root[13]=store(add(add(mul(wide(camera[9]),z),add(mul(wide(camera[5]),y),mul(wide(camera[1]),x))),wide(root[13])));
    root[14]=store(add(add(add(mul(y,wide(camera[6])),mul(x,wide(camera[2]))),mul(z,wide(camera[10]))),wide(root[14])));
}
// ELF 081B6742..081B67AE: the local root spills only on the absolute
// root's SQRTF fallback; the comparison consumes the live 1.5 product.
inline bool preferLocal(const Vec3& local,const Vec3& absolute)
{
    const auto square=[](const Vec3& v) {
        return add(add(mul(wide(v.x),wide(v.x)),mul(wide(v.y),wide(v.y))),mul(wide(v.z),wide(v.z)));
    };
    Real a=drag_arithmetic::root(square(local));
    const Real sq=square(absolute);
    Real b=squareRoot(sq);
    if (isNaN(b)) { a=wide(store(a)); b=wide(::sqrtf(store(sq))); }
    return greater(a,mul(b,wide(1.5f)));
}
inline Vec3 normalized(Vec3 value,Real square,bool storedTest)
{
    Real distance=sub(square,wide(1));
    if (storedTest) distance=wide(store(distance));
    const Real epsilon=wide(0.00000011920929f);
    if (greater(epsilon,bf2x87::abs(distance))) return value;
    if (greater(epsilon,bf2x87::abs(square))) return {0,0,0};
    const Real inverse=div(wide(1),drag_arithmetic::root(square));
    return {store(mul(wide(value.x),inverse)),store(mul(wide(value.y),inverse)),store(mul(wide(value.z),inverse))};
}
// ELF 081B70DD..081B71D2: first normalization tests the live distance;
// the second keeps the up product live in its square but stores its unit test.
inline Vec3 hitForce(Vec3 value,float up,float force)
{
    const auto square=[](const Vec3& v) {
        return add(add(mul(wide(v.y),wide(v.y)),mul(wide(v.x),wide(v.x))),mul(wide(v.z),wide(v.z)));
    };
    value=normalized(value,square(value),false);
    const Real y=mul(wide(value.y),wide(up));
    value.y=store(y);
    const Real sq=add(add(mul(wide(value.x),wide(value.x)),mul(y,y)),mul(wide(value.z),wide(value.z)));
    value=normalized(value,sq,true);
    return {store(mul(wide(value.x),wide(force))),store(mul(wide(value.y),wide(force))),store(mul(wide(value.z),wide(force)))};
}
// ELF 081B4F4F..081B500B / 081B5234..081B528A: compare live scaled
// lengths. Equal or unordered lengths bypass both normalization and final scaling.
inline Vec3 landingRay(const Vec3& speed,const float& height)
{
    const Real h=wide(height),x=mul(wide(speed.x),h),y=mul(wide(speed.y),h),z=mul(h,wide(speed.z));
    Vec3 value{store(x),store(y),store(z)};
    const Real x2=mul(x,x),z2=mul(z,z);
    Real square=add(add(mul(y,y),x2),z2);
    const Real bound=mul(wide(height),wide(height));
    if (!greater(square,bound)) {
        if (!greater(bound,square)) return value;
        value.y=-1;
        square=add(add(x2,wide(1)),z2);
    }
    value=normalized(value,square,true);
    const Real scale=wide(height);
    return {store(mul(wide(value.x),scale)),store(mul(wide(value.y),scale)),store(mul(scale,wide(value.z)))};
}
} } } }
#endif
