// [INFERRED] Placement of the dedicated ELF antenna expressions.
#pragma once
#include "LibrarySiteArithmetic.h"
#include "../../../Math/Mat4.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace antenna_arithmetic {
using namespace bf2x87;
// ELF 08168E00..08168E75: velocity stores do not feed the acceleration difference.
inline Vec3 motion(const Vec3& position,const Vec3& previous,const Vec3& oldVelocity,float dt,Vec3& velocity)
{
    const Real inverse=div(wide(1),wide(dt));
    const Real x=mul(sub(wide(position.x),wide(previous.x)),inverse);
    const Real y=mul(sub(wide(position.y),wide(previous.y)),inverse);
    const Real z=mul(sub(wide(position.z),wide(previous.z)),inverse);
    velocity={store(x),store(y),store(z)};
    return {store(sub(x,wide(oldVelocity.x))),store(sub(y,wide(oldVelocity.y))),store(sub(z,wide(oldVelocity.z)))};
}
// ELF 08168E9D..08168F6A: only the rotated Z survives its vector store.
inline Real rotate(Vec3& v,const Mat4& m)
{
    const Real x=wide(v.x),y=wide(v.y),z=wide(v.z);
    const Real a=add(add(mul(wide(m.m[0]),x),mul(wide(m.m[4]),y)),mul(wide(m.m[8]),z));
    const Real b=add(add(mul(wide(m.m[1]),x),mul(wide(m.m[5]),y)),mul(wide(m.m[9]),z));
    const Real c=add(add(mul(wide(m.m[2]),x),mul(wide(m.m[6]),y)),mul(wide(m.m[10]),z));
    v={store(a),store(b),store(c)};return c;
}
// ELF 08168F73..08169146: stores are observable; later operations retain the live values.
inline void spring(float& velocity,float& angle,Real acceleration,Real speed,float accelerationFactor,
                   float speedFactor,float stiffness,float damping,float limit,float dt,bool zSpring)
{
    const Real drive=zSpring?sub(mul(acceleration,wide(accelerationFactor)),mul(speed,wide(speedFactor)))
        :add(mul(speed,wide(speedFactor)),mul(acceleration,wide(accelerationFactor)));
    Real v=sub(wide(velocity),drive);velocity=store(v);
    v=sub(v,mul(wide(stiffness),wide(angle)));velocity=store(v);
    v=sub(v,mul(wide(damping),v));velocity=store(v);
    if(quietGreater(wide(.001f),bf2x87::abs(zSpring?v:wide(velocity))))velocity=0;
    const Real a=add(mul(wide(dt),wide(velocity)),wide(angle));angle=store(a);
    if(quietGreater(wide(.001f),bf2x87::abs(a)))angle=0;
    angle=store(library_site_arithmetic::clamp(wide(angle),-wide(limit),wide(limit)));
}
// ELF 0816918A..08169285: normalization and both clamps precede the single argument store.
inline Real target(float angleX,float angleZ)
{
    if(!quietGreater(bf2x87::abs(wide(angleX)),wide(.5f))&&!quietGreater(bf2x87::abs(wide(angleZ)),wide(.5f)))return wide(0);
    float x=-angleZ,y=angleX;
    const Real xx=wide(x),yy=wide(y),sq=add(mul(yy,yy),mul(xx,xx));
    if(!quietGreater(wide(FLT_EPSILON),bf2x87::abs(sub(sq,wide(1))))) {
        if(quietGreater(wide(1.4210855e-14f),bf2x87::abs(sq)))x=y=0;
        else {const Real inverse=div(wide(1),traversal_arithmetic::root(sq));x=store(mul(wide(x),inverse));y=store(mul(inverse,wide(y)));}
    }
    Real dot=add(mul(wide(y),wide(-1)),mul(wide(x),wide(0)));
    dot=library_site_arithmetic::clamp(dot,wide(-1),wide(1));
    dot=library_site_arithmetic::clamp(dot,wide(-1),wide(1));
    Real degrees=mul(libAcosf(store(dot)),wide(57.295776f)); // ELF calls 08169239
    if(quietGreater(wide(0),wide(x)))degrees=-degrees;
    return library_site_arithmetic::clamp(degrees,wide(-360),wide(360));
}
// ELF 0816939E..081694E5 / 081699DC..08169A27. Return the heading+wobble argument store.
inline float heading(float& saved,Real target,Real wobble,float dt)
{
    if(quietGreater(wide(0),target))target=add(target,wide(360));
    Real next=wide(saved);
    if(quietGreater(bf2x87::abs(wide(store(sub(next,target)))),wide(.0099999998f))) {
        const Real distance=bf2x87::abs(sub(target,next));
        Real direction=library_site_arithmetic::quietLessEqual(distance,wide(180))||isNaN(distance)?wide(1):wide(-1);
        if(quietGreater(next,target))direction=-direction;
        const Real product=mul(direction,distance),step=mul(add(product,product),wide(dt));
        if(!library_site_arithmetic::quietGreaterEqual(bf2x87::abs(step),distance)) {
            next=add(step,next);saved=store(next);
            if(quietGreater(wide(0),next))next=add(next,wide(360));
            else if(quietGreater(next,wide(360)))next=sub(next,wide(360));
        } else next=target;
        saved=store(next);
    }
    return store(add(wobble,next));
}
} } } }
#endif
