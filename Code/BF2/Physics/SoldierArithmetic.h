// Native dedicated expression carriers for the ia-32 soldier instructions.
#pragma once
#include "../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate instead of 30
#include "../Platform/X87Compat.h"
#include "../Math/Vec3.h"
#include "DragArithmetic.h"
#include <cstdint>
#include <cstring>
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace soldier_arithmetic {
using namespace bf2x87;
// ELF 081AA1B0..081AA1D8: products and the accumulated angle remain live.
inline float cameraAngle(float delta,float modifier,float factor,float angle)
{ return store(add(mul(mul(wide(delta),wide(modifier)),wide(factor)),wide(angle))); }
// ELF 081B73EF..081B7415: the unsigned saved tick spills before the delay addition.
inline float landedThreshold(unsigned int tick,float delay)
{
#if defined(BF2X87_NATIVE_EXTENDED)
    // [CHOSEN, not recovered] Compiler barrier for the native extended carrier.
    // Keep FILD's exact load observable: otherwise Clang folds the conversion
    // and binary32 store into CVTSI2SS, which follows MXCSR instead of x87.
    volatile Real exactTick=wide(tick);
    const float saved=store(exactTick);
#else
    const float saved=store(wide(tick));
#endif
    return store(add(mul(wide(tickrate::ticksPerSecondF()),wide(delay)),wide(saved)));
}
// ELF 081AEA8B..081AEAFB: use the live sum for strafe's epsilon test, float for forward.
inline Real smoothedInput(float input,float current,float rate)
{ return add(mul(sub(wide(input),wide(current)),wide(rate)),wide(current)); }
// ELF 081AE9EB..081AE9FE: the new progress is live in the speed blend.
inline Real poseSpeed(float target,float from,Real progress,float duration,float& savedProgress)
{
    const Real product=mul(sub(wide(target),wide(from)),progress);
    savedProgress=store(progress);
    return add(div(product,wide(duration)),wide(from));
}
// ELF 081AEB1B..081AEB7B: both direction products stay live through addition.
inline Vec3 direction(const Vec3& forward,float forwardInput,const Vec3& strafe,float strafeInput)
{
    return {store(add(mul(wide(forward.x),wide(forwardInput)),mul(wide(strafe.x),wide(strafeInput)))),
        store(add(mul(wide(forward.y),wide(forwardInput)),mul(wide(strafe.y),wide(strafeInput)))),
        store(add(mul(wide(forward.z),wide(forwardInput)),mul(wide(strafe.z),wide(strafeInput))))};
}
// ELF 081AF4B1..081AF52B: all affine products/additions stay live until the result.
inline Vec3 skeletonPoint(const float* m,const Vec3& p)
{
    return {store(add(add(add(mul(wide(m[4]),wide(p.y)),mul(wide(m[0]),wide(p.x))),mul(wide(m[8]),wide(p.z))),wide(m[12]))),
        store(add(add(mul(wide(m[9]),wide(p.z)),add(mul(wide(m[5]),wide(p.y)),mul(wide(m[1]),wide(p.x)))),wide(m[13]))),
        store(add(add(mul(wide(p.z),wide(m[10])),add(mul(wide(p.x),wide(m[2])),mul(wide(p.y),wide(m[6])))),wide(m[14])))};
}
// ELF 081AF8D0..081AF91E: live ratio, ordered clamps, double FLOOR argument,
// binary32 return spill, then CVTTSS2SI (integer indefinite for invalid input).
inline int ammoGauge(float current,float maximum)
{
    if (!greaterEqual(wide(maximum),wide(1))) return 0;
    Real value=mul(div(wide(current),wide(maximum)),wide(15));
    if (greater(wide(0),value)) value=wide(0);
    else value=greater(wide(15),value) ? value : wide(15);
    const float floored=store(wide(::floor(storeDouble(value))));
    return toIntTruncate(wide(floored));
}
// ELF 08375A19..08375A93: CVTSI2SS counts, live products/sums and reciprocal.
inline Vec3 frictionMean(const Vec3& previous,const Vec3& value,int count)
{
    const Real n=wide(static_cast<float>(count));
    const Real px=mul(wide(previous.x),n),py=mul(wide(previous.y),n),pz=mul(wide(previous.z),n);
    const Real x=add(px,wide(value.x)),y=add(py,wide(value.y)),z=add(pz,wide(value.z));
    const std::uint32_t bits=static_cast<std::uint32_t>(count)+1u;
    int next; std::memcpy(&next,&bits,sizeof(next));
    const Real inverse=div(wide(1),wide(static_cast<float>(next)));
    return {store(mul(x,inverse)),store(mul(y,inverse)),store(mul(z,inverse))};
}
// ELF 083767EE..08376847: differences stay live through blend and addition.
inline float interpolate(float older,float newer,float blend)
{ return store(add(wide(older),mul(sub(wide(newer),wide(older)),wide(blend)))); }
// ELF 083784BE..083784E0: radius is live, height and denominator are binary32.
inline float heightStep(float height,Real radius,int count)
{ return store(div(sub(wide(height),add(radius,radius)),wide(static_cast<float>(count-1)))); }
// ELF 0837AF24..0837AF57 / 0837B0D8..0837B115. Only the test copies nn to float.
inline Vec3 impulseProjection(const Vec3& speed,const Vec3& normal)
{
    const Real x=wide(normal.x),y=wide(normal.y),z=wide(normal.z);
    const Real nn=add(add(mul(y,y),mul(x,x)),mul(z,z));
    if (!greaterEqual(wide(0.00000011920929f),bf2x87::abs(wide(store(nn))))) {
        const Real dot=add(add(mul(-wide(speed.y),y),mul(-wide(speed.x),x)),mul(-wide(speed.z),z));
        const Real k=div(dot,nn);
        return {store(mul(x,k)),store(mul(y,k)),store(mul(k,z))};
    }
    return {0,0,0};
}
// ELF 0837B037..0837B042 (and +0x70/+0x74 material arms).
inline float materialMean(float first,float second)
{ return store(mul(add(wide(second),wide(first)),wide(0.5f))); }
// ELF 0837A972..0837A9DD: the static coefficient spills before gravity; both caps
// spill before division by thirty. The fifth power of the normal stays live.
inline float frictionCap(float friction,float normal,bool kinetic)
{
    const Real n=wide(normal),n2=mul(n,n),n5=mul(n,mul(n2,n2));
    Real coefficient=mul(wide(friction),wide(kinetic ? 4.8000002f : 7.1999998f));
    if (!kinetic) coefficient=wide(store(coefficient));
    const float numerator=store(mul(mul(coefficient,wide(9.8199997f)),n5));
    return store(div(wide(numerator),wide(tickrate::ticksPerSecondF())));
}
// ELF 0837AB26..0837ABAE / 0837AC58..0837ACC2 / 0837AD4B..0837ADB4.
// The demand is stored between the static and kinetic clips.
inline bool clipFriction(Vec3& demand,float cap)
{
    const Real x=wide(demand.x),y=wide(demand.y),z=wide(demand.z);
    const Real sq=add(add(mul(y,y),mul(x,x)),mul(z,z));
    if (!(greater(sq,mul(wide(cap),wide(cap))) && greater(sq,wide(0.0000010000001f)))) return false;
    const Real k=div(bf2x87::abs(wide(cap)),drag_arithmetic::root(sq));
    demand={store(mul(x,k)),store(mul(y,k)),store(mul(k,z))};
    return true;
}
// ELF 081AF759..081AF794: SETA rejects only ordered water > clearance.
inline bool canGoProne(float radius,float y,float clearance,Real water,float timer0,float timer3)
{
    return !greater(water,sub(add(wide(radius),wide(y)),wide(clearance)))
        && !greaterOrUnordered(wide(timer0),wide(0)) && greaterEqual(wide(0),wide(timer3));
}
// ELF 081B3CDF..081B3D34: FCMOVBE selects the product on unordered.
inline float spring(float stiffness,float displacement,float dt,float minimum)
{
    Real step=mul(mul(mul(wide(displacement),wide(displacement)),wide(stiffness)),wide(dt));
    if (greater(wide(minimum),step)) step=wide(minimum);
    if (greater(wide(displacement),wide(0))) {
        const Real value=sub(wide(displacement),step);
        return !greaterEqual(wide(0.0001f),value) ? store(value) : 0.0f;
    }
    if (greater(wide(0),wide(displacement))) {
        const Real value=add(wide(displacement),step);
        return !greaterEqual(value,wide(-0.0001f)) ? store(value) : 0.0f;
    }
    return displacement;
}
} } } }
#endif
