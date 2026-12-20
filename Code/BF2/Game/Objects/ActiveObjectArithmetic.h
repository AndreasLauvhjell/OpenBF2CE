// Native dedicated arithmetic at the original object's stores and comparisons.
// [CHOSEN, not recovered] Helper factoring; the cited ELF determines the operations.
#ifndef BF2_GAME_OBJECTS_ACTIVEOBJECTARITHMETIC_H
#define BF2_GAME_OBJECTS_ACTIVEOBJECTARITHMETIC_H
#include "../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate instead of 30
#include "../../Platform/X87Compat.h"
#include "../../Platform/ObjectTickLibrary.h"
#include "../../Math/Vec3.h"
#include <initializer_list>
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace active_object_arithmetic {
using namespace bf2x87;
// ELF 080F6F1D..080F6F7D: the radius and both sums stay live.
inline Real gasDistanceSquared(float x,float y,float z)
{ return add(add(mul(wide(x),wide(x)),mul(wide(y),wide(y))),mul(wide(z),wide(z))); }
inline bool gasNear(Real radiusSquared,Real distanceSquared)
{ return greater(mul(radiusSquared,wide(5)),distanceSquared); }
inline bool gasInside(Real radiusSquared,Real distanceSquared)
{ return greater(radiusSquared,distanceSquared); }
// ELF 080F743D..080F744A / 081BA9BA..081BA9C3: one float product store.
inline float tickProduct(float dt,float rate) { return store(mul(wide(dt),wide(rate))); }
// ELF 0831C280..0831C2CE: each transformed vertex component stores once.
inline float vertexComponent(float x,float y,float z,const float* v)
{ return store(add(add(mul(wide(x),wide(v[0])),mul(wide(y),wide(v[1]))),mul(wide(z),wide(v[2])))); }
// ELF 0831C6BA..0831C771: selected heights stay live through sweep and center.
inline void soldierSweep(float objectY,const Vec3& position,bool extend,Vec3& center,Vec3& sweep)
{
    Real bottom=wide(1),top=wide(-1);
    if(extend) {
        const Real first=sub(wide(objectY),wide(position.y));
        bottom=greater(wide(-1),first)?first:wide(-1);
        const Real second=sub(wide(objectY),wide(position.y));
        top=greater(wide(1),second)?wide(1):second;
    }
    sweep={0,store(sub(top,bottom)),0};
    center={store(add(wide(position.x),wide(0))),store(add(bottom,wide(position.y))),
        store(add(wide(position.z),wide(0)))};
}
// ELF 080F71F2..080F720D: FSTS preserves the timer for the branch and division.
inline Real decay(float& timer,float dt)
{ const Real live=sub(wide(timer),wide(dt)); timer=store(live); return live; }
inline float blur(Real timer,float duration)
{ return store(div(timer,wide(duration))); }
// ELF 080F7759..080F776A: the binary64 clock return is not stored as float.
inline bool refreshNightVision(double time,float stamp)
{ return greaterEqual(sub(wide(time),wide(stamp)),wide(1)); }
// ELF 080F784D: narrow the reloaded clock on x87, independently of SSE rounding.
inline float nightVisionStamp(double time)
{
#if defined(BF2X87_SOFT_EXTENDED)
    const Real live=wide(time);
#else
    const volatile Real live=wide(time);
#endif
    return store(live);
}
// ELF 080F7784..080F778D: unordered timers skip the decrement.
inline void nightVisionTimer(float& timer,float dt)
{ if(greater(wide(timer),wide(0)))timer=store(sub(wide(timer),wide(dt))); }
// ELF 081BA354..081BA3C0 / 081BA595..081BA601: FSTS does not round the deltas.
inline Real distance(const Vec3& a,const Vec3& b)
{
    const Real x=sub(wide(b.x),wide(a.x)),y=sub(wide(b.y),wide(a.y)),z=sub(wide(b.z),wide(a.z));
    return rootFloat(add(add(mul(x,x),mul(y,y)),mul(z,z)));
}
// ELF 08190133..08190340 / 08190433..0819064E.
inline Vec3 scale(const Vec3& v,float factor)
{ return {store(mul(wide(v.x),wide(factor))),store(mul(wide(v.y),wide(factor))),store(mul(wide(v.z),wide(factor)))}; }
inline Vec3 offset(const Vec3& a,const Vec3& b)
{ return {store(add(wide(a.x),wide(b.x))),store(add(wide(a.y),wide(b.y))),store(add(wide(a.z),wide(b.z)))}; }
inline Vec3 difference(const Vec3& a,const Vec3& b)
{ return {store(sub(wide(a.x),wide(b.x))),store(sub(wide(a.y),wide(b.y))),store(sub(wide(a.z),wide(b.z)))}; }
inline bool terrainSnap(float bottom,float y,Real height)
{ return greater(-wide(bottom),sub(wide(y),height)); }
// ELF 081907C4..08190830: stored components, live squares, then a float root.
inline float spawnerDistance(const Vec3& a,const Vec3& b,Vec3& delta)
{
    const Real x=sub(wide(b.x),wide(a.x)),y=sub(wide(b.y),wide(a.y)),z=sub(wide(b.z),wide(a.z));
    delta={store(x),store(y),store(z)};
    return store(rootFloat(add(add(mul(x,x),mul(y,y)),mul(z,z))));
}
// ELF 08190847..081908BA / 08190A04..08190A76; unit delta narrows before ABS.
inline void normalizeLive(Vec3& v,Real x,Real y,Real z)
{
    const Real squared=add(add(mul(x,x),mul(y,y)),mul(z,z));
    const Real epsilon=wide(1.1920929e-7f);
    if (greater(epsilon,bf2x87::abs(wide(store(sub(squared,wide(1))))))) return;
    if (greater(epsilon,bf2x87::abs(squared))) { v={0,0,0}; return; }
    const Real inverse=div(wide(1),rootFloat(squared));
    v={store(mul(wide(v.x),inverse)),store(mul(wide(v.y),inverse)),store(mul(wide(v.z),inverse))};
}
inline void normalize(Vec3& v) { normalizeLive(v,wide(v.x),wide(v.y),wide(v.z)); }
// ELF 081C79CF..081C7AB8 / 081C7B7D..081C7C39: normalize uses live differences.
inline void targetDirection(Vec3& result,const Vec3& finish,const Vec3& current)
{
    const Real x=sub(wide(finish.x),wide(current.x)),y=sub(wide(finish.y),wide(current.y)),z=sub(wide(finish.z),wide(current.z));
    result={store(x),store(y),store(z)};
    normalizeLive(result,x,y,z);
}
// ELF 081C745A..081C75E1: live remaining length and speed; the step vector stores first.
inline bool targetTranslation(Vec3& current,const Vec3& finish,const Vec3& direction,float dt,float speed)
{
    const Real amount=mul(wide(dt),wide(speed));
    Real remaining=distance(current,finish);
    const Vec3 step={store(mul(amount,wide(direction.x))),store(mul(amount,wide(direction.y))),store(mul(amount,wide(direction.z)))};
    const Real squared=gasDistanceSquared(step.x,step.y,step.z);
    Real stepLength=squareRoot(squared);
    // ELF 081C75EC..081C75FE: the SQRTF fallback spills the other live root.
    if (isNaN(stepLength))
    {
        remaining=wide(store(remaining)); // 081C75F0, before the library call
        stepLength=wide(::sqrtf(store(squared))); // 081C75F6 / 081C75F9
    }
    // ELF 081C7533/081C7537: FUCOMIP/JB also continues on unordered.
    if (!ordered(stepLength,remaining) || less(stepLength,remaining)) { current=offset(step,current); return false; }
    current=finish; return true;
}
// ELF 081C765D..081C768B: the upper wrap compares live; the lower wrap reloads.
inline float targetRotation(float current,float direction,float speed,float dt)
{
    Real value=add(mul(mul(wide(direction),wide(speed)),wide(dt)),wide(current));
    float stored=store(value);
    if (greater(value,wide(360))) stored=store(sub(value,wide(360)));
    if (greater(wide(-360),wide(stored))) stored=store(add(wide(stored),wide(360)));
    return stored;
}
// ELF 081DC698..081DC6B3 / 081DC7D0..081DC7E7: compare strength before storing.
inline void closeShake(float& value,const Vec3& own,const Vec3& other,float range)
{
    const Real strength=div(sub(wide(range),distance(own,other)),wide(range));
    if (greater(strength,wide(value))) value=store(strength);
}
// ELF 081FB1A6..081FB1BB / 081FB7F5..081FB810: unordered intensity is retained.
inline float effectIntensity(Real value)
{
    if (greater(wide(0),value)) value=wide(0);
    else if (greater(value,wide(1))) value=wide(1);
    return store(value);
}
// ELF 081FA152..081FA195: both roots precede the magnitude store.
inline float effectSpeed(const Vec3& speed)
{ return store(rootFloat(rootFloat(gasDistanceSquared(speed.x,speed.y,speed.z)))); }
// ELF 081FB295..081FB2DA: three float stores in the forward dot product.
inline float effectForward(const Vec3& speed,const Vec3& forward)
{
    float value=store(mul(wide(speed.x),wide(forward.x)));
    value=store(add(mul(wide(speed.y),wide(forward.y)),wide(value)));
    return store(add(mul(wide(speed.z),wide(forward.z)),wide(value)));
}
// ELF 081FB744..081FB776: six factors in evaluation order, then the range origin.
inline Real effectScale(float low,float high,const float (&factors)[6])
{
    Real value=sub(wide(high),wide(low));
    for (int i : {0,3,4,2,1,5}) value=mul(value,wide(factors[i]));
    return add(value,wide(low));
}
inline Vec3 advance(const Vec3& base,const Vec3& direction,Real amount)
{ return {store(add(mul(wide(direction.x),amount),wide(base.x))),store(add(mul(wide(direction.y),amount),wide(base.y))),store(add(mul(wide(direction.z),amount),wide(base.z)))}; }
// ELF 08190AD3..08190B3C: SSE integer loads followed by live division and products.
inline Real step(float remaining,int tries,int attempt)
{ return mul(div(wide(remaining),wide(static_cast<float>(tries))),wide(static_cast<float>(attempt))); }
// ELF 08190BA4..08190C1E: only the X subtraction has a float scratch store.
inline bool unmoved(const Vec3& a,const Vec3& b)
{
    const Real epsilon=wide(1.1920929e-7f);
    return greaterEqual(epsilon,bf2x87::abs(wide(store(sub(wide(a.x),wide(b.x))))))
        && greaterEqual(epsilon,bf2x87::abs(sub(wide(a.y),wide(b.y))))
        && greaterEqual(epsilon,bf2x87::abs(sub(wide(a.z),wide(b.z))));
}
// ELF 08219F6E..08219F8D / 08219FAE..08219FCD: binary64 ceil argument, then float/SSE.
inline int damagePercent(float hitPoints,Real maximum)
{
    const double argument=storeDouble(mul(div(wide(hitPoints),maximum),wide(100)));
    const auto ceiling=libCeil(argument); // ELF calls 08219F7A / 08219FBA
    return toIntTruncate(wide(store(ceiling)));
}
// ELF 0821B3F3..0821B427: retain all three dot products through the comparison.
inline bool upsideDown(const Vec3& up,const Vec3& normal)
{
    const Real dot=add(add(mul(wide(up.y),wide(normal.y)),mul(wide(up.x),wide(normal.x))),mul(wide(up.z),wide(normal.z)));
    return greater(wide(.30000001f),dot);
}
// ELF 0821B2D2..0821B2D6: JB includes unordered damage rates.
inline bool upsideDamage(float rate) { return !greaterEqual(wide(.0099999998f),wide(rate)); }
// ELF 081863A5..081863A7: JBE aborts for unordered kit restore rates.
inline bool kitRateMustAbort(float rate) { return !(rate<.2f); }
// ELF 0821CA1D..0821CA2E / 0821C51A..0821C534 / 0821C7A5..0821C7B8.
inline bool after(float time,float delay,float stamp)
{ return greater(wide(time),add(wide(delay),wide(stamp))); }
// ELF 0821CAC1..0821CAE1: SSE int load, live scale, jitter, and clock subtraction.
inline float waterCheckTime(float time,int draw)
{
    const Real roll=mul(wide(static_cast<float>(draw)),wide(5.9604645e-08f));
    return store(sub(wide(time),add(mul(roll,wide(.30000001f)),wide(0))));
}
// ELF 0821C5AD..0821C5C9: clamp unordered to zero before the live expiry test.
inline float wreckRemaining(float duration,float stamp,float time,bool& expired)
{
    Real left=sub(add(wide(duration),wide(stamp)),wide(time));
    if (!greater(left,wide(0))) left=wide(0);
    expired=greaterEqual(wide(0),left);
    return store(left);
}
// ELF 0821C646..0821C663: denominator is live; the quotient is stored before AI dispatch.
inline float wreckBleed(float hp,float duration)
{ return store(div(wide(hp),mul(wide(tickrate::ticksPerSecondF()),wide(duration)))); }
// ELF 08166EFE..08166F18: binary64 radius reload; float scale after the root.
inline float normalScale(double radius,Real logarithm)
{ return store(rootDouble(div(mul(logarithm,wide(-2)),wide(radius)))); }
// ELF 081BA789..081BA7C5 / 081BA911..081BA94B: compare the reloaded stock.
inline float regenerate(float stock,float dt,float rate,float maximum)
{
    const float result=store(add(wide(stock),mul(wide(dt),wide(rate))));
    return greater(wide(result),wide(maximum)) ? maximum : result;
}
// ELF 081BA997..081BA9B4: health instead compares the live FSTS result.
inline float regenerateHealth(float stock,float dt,float rate,float maximum)
{
    const Real result=add(wide(stock),mul(wide(dt),wide(rate)));
    const float stored=store(result);
    return greater(result,wide(maximum)) ? maximum : stored;
}
// ELF 081BA7E0..081BA860: store before CVTTSS2SI and use SSE integer conversion.
inline int depotAmount(float time,float rate) { return toIntTruncate(wide(store(mul(-wide(time),wide(rate))))); }
inline float depotTime(float time,int amount,float inverse)
{ return store(add(mul(wide(static_cast<float>(amount)),wide(inverse)),wide(time))); }
// ELF 081B9E56..081B9E83 / 081B9ECD..081B9EE6: unused is loaded exactly with FILDLL.
inline float ammoLeft(float stock,int requested,unsigned unused,bool limited)
{
    const Real spent=sub(limited ? wide(stock) : wide(static_cast<float>(requested)),wide(unused));
    return store(sub(wide(stock),spent));
}
// ELF 081B9E27..081B9E3E / 081BA05F..081BA069: JBE includes unordered stocks.
inline bool limitedAmmo(float stock,int requested)
{ return !greater(wide(stock),wide(static_cast<float>(requested))); }
inline bool limitedRepair(float stock,float rate) { return !greater(wide(stock),wide(rate)); }
// ELF 081BA0DE..081BA0F7: SSE integer conversion, then one float subtraction store.
inline float repairStock(float stock,int spent)
{ return store(sub(wide(stock),wide(static_cast<float>(spent)))); }
// ELF 081BA085..081BA0C4 / 081BA135..081BA170: float stores precede both SSE truncations.
inline int repairLeftover(float amount,float maximum,float current)
{ return toIntTruncate(wide(store(sub(wide(amount),sub(wide(maximum),wide(current)))))); }
inline int repairUsed(float amount,int leftover)
{ return leftover<0 ? toIntTruncate(wide(amount)) : toIntTruncate(wide(store(sub(wide(amount),wide(static_cast<float>(leftover)))))); }
} } }
#endif
#endif
