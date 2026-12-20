// Native dedicated expression carriers for soldier collision resolution.
#pragma once
#include "SoldierContactArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace soldier_resolution_arithmetic {
using namespace bf2x87;
// ELF 08377920..08377965: each difference has an FSTS copy before squaring.
inline Real closingSquared(const Vec3& tangent,const Vec3& speed)
{
    const auto d=soldier_contact_arithmetic::difference(tangent,speed);
    (void)store(d.x); const Real x=mul(d.x,d.x);
    (void)store(d.y); const Real y=mul(d.y,d.y);
    (void)store(d.z); const Real z=mul(d.z,d.z);
    return add(z,add(x,y));
}
// ELF 083721AA..08372215: velocity differences, root, radius sum and square
// stay live until the final binary32 reach-squared store.
inline float reachSquared(const Vec3& velocity,const Vec3& otherVelocity,
                          float radius,float otherRadius,float dt)
{
    const auto difference=soldier_contact_arithmetic::difference(velocity,otherVelocity);
    (void)store(difference.y); (void)store(difference.z); (void)store(difference.x);
    const Real root=drag_arithmetic::root(drag_arithmetic::squared(difference));
    const Real reach=sub(add(wide(radius),wide(otherRadius)),mul(root,wide(dt)));
    return store(mul(reach,reach));
}
// ELF 0837719E..0837721C / 08377663..083776E3: FSTS copies of the bounce
// products are never reloaded before the impulse modifier is applied.
inline Vec3 accumulatedImpulse(const Vec3& speed,float elasticity,float modifier)
{
    const Real bounce=add(wide(elasticity),wide(1));
    const Real x=mul(wide(speed.x),bounce),y=mul(wide(speed.y),bounce),z=mul(wide(speed.z),bounce);
    (void)store(x); (void)store(y); (void)store(z);
    return {store(mul(x,wide(modifier))),store(mul(y,wide(modifier))),store(mul(z,wide(modifier)))};
}
// ELF 0837A0C9..0837A194: scaled/rotated copies are FSTS, not reloads.
inline Vec3 foot(const float* matrix,const float* vertex,float scale,const Vec3& position)
{
    const soldier_contact_arithmetic::Vector scaled{mul(wide(scale),wide(vertex[0])),
        mul(wide(scale),wide(vertex[1])),mul(wide(scale),wide(vertex[2]))};
    (void)soldier_contact_arithmetic::stored(scaled);
    const auto rotated=soldier_contact_arithmetic::rotated(matrix,scaled);
    (void)soldier_contact_arithmetic::stored(rotated);
    return soldier_contact_arithmetic::stored(soldier_contact_arithmetic::translated(rotated,position));
}
} } } }
#endif
