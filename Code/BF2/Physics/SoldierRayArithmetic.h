// Native dedicated segment/sphere contact expressions.
#pragma once
#include "SoldierContactArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace soldier_ray_arithmetic {
using namespace bf2x87;
// ELF 0837BEC0..0837C1E7. GCC spills the first square and the first pair sum
// in the direction norm, and reloads the final float norm for the denominator.
inline bool entersSphere(Vec3* position,Vec3* normal,const Vec3& start,const Vec3& end,
                         const Vec3& center,float radius)
{
    using soldier_contact_arithmetic::Vector;
    const Vector p=soldier_contact_arithmetic::difference(start,center);
    (void)soldier_contact_arithmetic::stored(p);
    const Real c=sub(add(mul(p.z,p.z),add(mul(p.y,p.y),mul(p.x,p.x))),mul(wide(radius),wide(radius)));
    if (greaterEqual(wide(0),c)) return false;
    const Vector q=soldier_contact_arithmetic::difference(end,center);
    (void)soldier_contact_arithmetic::stored(q);
    const Vector d{sub(q.x,p.x),sub(q.y,p.y),sub(q.z,p.z)};
    const Vec3 direction=soldier_contact_arithmetic::stored(d);
    const float xx=store(mul(d.x,d.x));
    const float xy=store(add(mul(d.y,d.y),wide(xx)));
    const Real a=add(mul(d.z,d.z),wide(xy));
    const float savedA=store(a);
    Real b=add(mul(p.z,d.z),add(mul(p.y,d.y),mul(p.x,d.x)));
    b=add(b,b);
    const Real discriminant=sub(mul(b,b),mul(c,mul(a,wide(4))));
    if (greaterEqual(wide(0),discriminant)) return false;
    Real root,numerator;
    if (greater(wide(0),b)) {
        const float negativeB=-store(b);
        root=drag_arithmetic::root(discriminant);
        numerator=sub(wide(negativeB),root);
    } else {
        root=squareRoot(discriminant);
        if (isNaN(root)) {
            b=wide(store(b));
            root=wide(::sqrtf(store(discriminant)));
        }
        numerator=sub(root,b);
    }
    const Real fraction=div(numerator,add(wide(savedA),wide(savedA)));
    if (!greater(wide(1),fraction) || !greaterEqual(fraction,wide(0))) return false;
    if (position) {
        position->x=store(add(mul(wide(direction.x),fraction),wide(start.x)));
        position->y=store(add(mul(wide(direction.y),fraction),wide(start.y)));
        position->z=store(add(mul(fraction,wide(direction.z)),wide(start.z)));
    }
    if (normal) *normal=soldier_contact_arithmetic::travelDirection(
        Vec3{-direction.x,-direction.y,-direction.z});
    return true;
}
} } } }
#endif
