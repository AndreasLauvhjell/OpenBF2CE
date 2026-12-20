// [INFERRED] Shared placement for dedicated ragdoll integration expressions.
#pragma once
#include "RagDollConstraintArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace anim { namespace simulation_arithmetic {
using namespace constraint_arithmetic;
// ELF 08341E94..08341EF3: only X's interpolation product survives its store.
inline float interpolate(float current,float target,float factor,bool live)
{
    const Real delta=sub(wide(target),wide(current)); store(delta);
    const Real step=mul(delta,wide(factor));
    const float saved=store(step);
    return store(add(live ? step : wide(saved),wide(current)));
}
// ELF 08341F93..0834209F: the displacement stays live through the mean;
// Y/Z half-products spill before addition to the current position.
inline float integrate(float current,float previous,float acceleration,float dt,float last,float& displacement,bool live)
{
    const Real delta=sub(wide(current),wide(previous)); store(delta);
    const Real first=mul(wide(acceleration),wide(dt)); store(first);
    const Real second=mul(first,wide(dt)); store(second);
    const Real d=add(delta,second); displacement=store(d);
    const Real mean=add(d,wide(last)); store(mean);
    const Real step=mul(mean,wide(0.5f));
    const float saved=store(step);
    return store(add(live ? step : wide(saved),wide(current)));
}
// ELF 08342148..0834219E: inverse mass stays live, Y/Z force products spill.
inline Vec3 acceleration(const Vec3& old,const Vec3& force,float mass,Real gravity)
{
    const Real inverse=div(wide(1),wide(mass));
    const Real x=mul(wide(force.x),inverse);
    store(x);
    const float y=store(mul(wide(force.y),inverse)),z=store(mul(inverse,wide(force.z)));
    Vec3 result{store(add(x,wide(old.x))),store(add(wide(y),wide(old.y))),store(add(wide(z),wide(old.z)))};
    result.y=store(add(gravity,wide(result.y)));
    return result;
}
// ELF 083463FA..08346580: the world coordinates remain live for history.
inline Vector worldPoint(const float* t,const Vec3& p)
{
    return {add(add(add(mul(wide(t[0]),wide(p.x)),mul(wide(t[4]),wide(p.y))),mul(wide(t[8]),wide(p.z))),wide(t[12])),
        add(add(mul(wide(t[9]),wide(p.z)),add(mul(wide(t[5]),wide(p.y)),mul(wide(t[1]),wide(p.x)))),wide(t[13])),
        add(add(mul(wide(p.z),wide(t[10])),add(mul(wide(p.x),wide(t[2])),mul(wide(p.y),wide(t[6])))),wide(t[14]))};
}
// ELF 0834008E..083400EF: live FSQRT and scale quotient, no speed/factor spills.
inline Vec3 inherited(const Vec3& v,float maximum)
{
    const Real speed=rootAcross(add(add(mul(wide(v.y),wide(v.y)),mul(wide(v.x),wide(v.x))),mul(wide(v.z),wide(v.z))));
    if (!greater(speed,wide(maximum))) return v;
    const Real k=div(wide(maximum),speed);
    return {store(mul(wide(v.x),k)),store(mul(wide(v.y),k)),store(mul(k,wide(v.z)))};
}
} } }
#endif
