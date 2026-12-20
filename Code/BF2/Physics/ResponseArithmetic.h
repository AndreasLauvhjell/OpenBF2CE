// [INFERRED] Shared placement for collision-response ELF arithmetic.
#pragma once
#include "MomentArithmetic.h"
#include "../Math/Mat4.h"
#include <cfloat>

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace response_arithmetic {
using namespace moment_arithmetic;
inline Vector plus(const Vector& a,const Vector& b)
{ return {add(a.x,b.x),add(a.y,b.y),add(a.z,b.z)}; }
inline Vector minus(const Vector& a,const Vector& b)
{ return {sub(a.x,b.x),sub(a.y,b.y),sub(a.z,b.z)}; }
inline Vector times(const Vector& a,Real b)
{ return {mul(a.x,b),mul(a.y,b),mul(a.z,b)}; }
// ELF 08366B11..08366B9F / 08366F86..08366FF8: no lane spill before the consumer.
inline Vector rotate(const Mat4& t,const Vec3& v)
{
    const auto lane=[&](int i) { return add(add(mul(wide(t.m[4+i]),wide(v.y)),
        mul(wide(t.m[i]),wide(v.x))),mul(wide(t.m[8+i]),wide(v.z))); };
    return {lane(0),lane(1),lane(2)};
}
inline Vector translation(const Mat4& t) { return {wide(t.m[12]),wide(t.m[13]),wide(t.m[14])}; }
inline Vector transform(const Mat4& t,const Vec3& v) { return plus(rotate(t,v),translation(t)); }
// ELF 08368FB5..08368FEC spills the first vertex's X product and first sum.
inline Vector firstTreeVertex(const Mat4& t,const Vec3& v)
{
    Vector out=transform(t,v);
    const float x=store(mul(wide(t.m[0]),wide(v.x)));
    const float xy=store(add(mul(wide(t.m[4]),wide(v.y)),wide(x)));
    out.x=wide(store(add(add(mul(wide(t.m[8]),wide(v.z)),wide(xy)),wide(t.m[12]))));
    return out;
}
// ELF 08369151..083691B6 and 083693AF..083693C2.
inline Real dot(const Vector& a,const Vector& b)
{ return add(add(mul(a.y,b.y),mul(a.x,b.x)),mul(a.z,b.z)); }
// ELF 08369B1E..08369BA4 / 08368789..0836880F: live near-one and magnitude tests.
inline void normalize(Vec3& v,Real length)
{
    if (less(bf2x87::abs(sub(length,wide(1))),wide(FLT_EPSILON))) return;
    if (less(bf2x87::abs(length),wide(FLT_EPSILON))) { v={0,0,0}; return; }
    v=stored(times(load(v),div(wide(1),root(length))));
}
inline void normalize(Vec3& v) { normalize(v,squaredXYZ(load(v))); }
// ELF 08367E34..08367E61: share has already spilled; the upper limit has not.
inline Real clampedShare(float share,float minimum)
{
    const Real s=wide(share),low=wide(minimum),high=sub(wide(1),low);
    if (greater(low,s)) return low;
    return greater(s,high) ? high : s;
}
// ELF 0836B56E..0836B5A8/0836C380..0836C3C8: the denominator's test spills,
// but the quotient consumes its live value and the live input Y.
inline Vector projectOn(const Vector& value,const Vector& axis,bool spillTest=true)
{
    const Real denominator=squaredXYZ(axis);
    const Real tested=spillTest ? wide(store(denominator)) : denominator;
    if (lessEqual(bf2x87::abs(tested),wide(FLT_EPSILON))) return {wide(0),wide(0),wide(0)};
    return times(axis,div(dot(value,axis),denominator));
}
// ELF 0836B820..0836B86C: the difference stays live for each epsilon test.
inline Vec3 snappedDifference(const Vec3& a,const Vec3& b)
{
    Vector d=difference(a,b);
    const auto lane=[](Real x) { return less(bf2x87::abs(x),wide(0.001f)) ? 0.0f : store(x); };
    return {lane(d.x),lane(d.y),lane(d.z)};
}
// ELF 0836C9AE..0836CA09: ratio scratch spills but the first square is live.
inline float contactDrive(Real slip,float spin,float y,float slopeGain)
{
    float drive=store(slip);
    if (std::fabs(spin)>0.1f) {
        const Real ratio=div(slip,wide(spin));
        const float saved=store(ratio);
        drive=store(mul(mul(mul(ratio,ratio),wide(saved)),wide(spin)));
    }
    Real gain=wide(y);
    if (!less(gain,wide(1))) gain=wide(1);
    if (less(gain,wide(-1))) gain=wide(-1);
    return store(mul(add(mul(gain,wide(slopeGain)),wide(1)),wide(drive)));
}
// ELF 0836CCDE..0836CCFE: no store in the normal-power loop.
inline Real contactNormalPower(float normal,int extra)
{
    const Real ny=less(wide(normal),wide(0)) ? wide(0) : wide(normal);
    Real power=ny;
    for (int i=extra;i>0;--i) power=mul(power,ny);
    return power;
}
// ELF 0836CD0D..0836CDB5 / 0836D0D4..0836D176: test live lanes, scale saved lanes.
inline bool clipContactFriction(Vec3& saved,const Vector& live,Real limit)
{
    const Real length=squaredXYZ(live);
    if (!greater(length,mul(limit,limit)) || !greater(length,wide(0.0000010000001f))) return false;
    Real denominator=squareRoot(length);
    if (isNaN(denominator)) { limit=wide(store(limit)); denominator=wide(::sqrtf(store(length))); }
    saved=stored(times(load(saved),div(bf2x87::abs(limit),denominator)));
    return true;
}
// ELF 0836B090..0836B123: both curve arms return live in ST(0).
inline Real frictionCurveExtended(float slip,float peakAt,float minimum)
{
    const Real s=wide(slip),peak=wide(peakAt),floor=wide(minimum),one=wide(1);
    const Real sign=greater(s,wide(0)) ? one : less(s,wide(0)) ? wide(-1) : wide(0);
    const Real magnitude=wide(std::fabs(slip));
    Real value;
    if (!greaterEqual(peak,magnitude)) {
        value=add(mul(div(sub(one,floor),sub(peak,one)),sub(magnitude,one)),floor);
        if (!greater(value,floor)) value=floor;
    } else value=div(magnitude,peak);
    return mul(value,sign);
}
// ELF 0836B3C0..0836B419: live Euler step and friction; unordered selects zero.
inline Real wheelSpeedExtended(float spin,Real torque,float friction,float inertia,float dt)
{
    const Real next=add(mul(div(torque,wide(inertia)),wide(dt)),wide(spin));
    const Real sign=greater(next,wide(0)) ? wide(1) : less(next,wide(0)) ? wide(-1) : wide(0);
    const Real drag=mul(div(wide(friction),wide(inertia)),wide(dt));
    const Real magnitude=sub(bf2x87::abs(next),drag);
    return mul(greater(magnitude,wide(0)) ? magnitude : wide(0),sign);
}
// ELF 0836B440..0836B482: gravity return, projection, dot and radius stay live.
inline Real slopeTorqueExtended(const Vec3& n,const Vec3& f,float radius,float mass,Real gravity)
{
    const Real g=mul(gravity,wide(mass)),zero=wide(0);
    const Real along=add(add(mul(wide(n.y),g),mul(wide(n.x),zero)),mul(zero,wide(n.z)));
    return mul(add(add(mul(sub(g,mul(wide(n.y),along)),wide(f.y)),
        mul(sub(zero,mul(wide(n.x),along)),wide(f.x))),
        mul(sub(zero,mul(wide(n.z),along)),wide(f.z))),wide(radius));
}
// ELF 0836665F..083666E8: the norm stays live; only its difference from one spills.
inline void wheelNormal(Vec3& n)
{
    const Real length=squared(load(n));
    if (less(wide(std::fabs(store(sub(length,wide(1))))),wide(FLT_EPSILON))) return;
    if (less(bf2x87::abs(length),wide(FLT_EPSILON))) { n={0,1,0}; return; }
    const Real inverse=div(wide(1),root(length));
    n.y=store(mul(wide(n.y),inverse));
    n.z=store(mul(wide(n.z),inverse));
    n.x=store(mul(wide(n.x),inverse));
}
// ELF 08366737..083667BA retains both dots, the clamp, and the zero tests live.
inline Vector wheelAdjust(const Vec3& position,const Vec3& rootPosition,const float* d)
{
    const Real p=add(add(mul(wide(position.y),wide(d[1])),mul(wide(position.x),wide(d[0]))),
        mul(wide(position.z),wide(d[2])));
    const Real r=add(add(mul(wide(rootPosition.x),wide(d[0])),mul(wide(rootPosition.y),wide(d[1]))),
        mul(wide(rootPosition.z),wide(d[2])));
    Real t=sub(p,r);
    if (!less(t,wide(1))) t=wide(1);
    if (!greater(t,wide(0))) t=wide(0);
    return {mul(wide(d[0]),t),mul(wide(d[1]),t),mul(wide(d[2]),t)};
}
// ELF 08365D40..08366099; the vector passed to the node is the final binary32 boundary.
inline Vec3 contactImpulse(const Vec3& negativeSpeed,const Vec3& normal,float normalSpeed,
                           float inverseTotal,float elasticity,float friction,
                           float frictionScale,float elasticityScale,float maximum)
{
    const Real w=greater(wide(normalSpeed),wide(0)) ? wide(normalSpeed) : wide(0);
    const Vector weighted{mul(wide(negativeSpeed.x),w),mul(wide(negativeSpeed.y),w),
        mul(wide(negativeSpeed.z),w)};
    // FST scratch copies raise the image's binary32 exceptions without narrowing ST(0).
    stored(weighted);
    const Vector v{mul(weighted.x,wide(inverseTotal)),mul(weighted.y,wide(inverseTotal)),
        mul(weighted.z,wide(inverseTotal))};
    const Vec3 saved=stored(v);
    const Real s=mul(mul(w,wide(normalSpeed)),wide(inverseTotal));
    const Vector normalPart=times(load(normal),s);
    store(normalPart.x);
    const Vector tangent=minus(v,normalPart);
    Vec3 direction=stored(tangent);
    const Real xy=add(mul(tangent.y,tangent.y),mul(tangent.x,tangent.x));
    const Real zz=mul(tangent.z,tangent.z);
    store(normalPart.y); // ELF 08365E47: FSTP binary32 scratch copy.
    const Real tangentSquared=add(zz,xy);
    store(normalPart.z); // ELF 08365E53: FSTP binary32 scratch copy.
    if (!greater(tangentSquared,wide(0.001f))) direction={0,0,0};
    else {
        const Real inverse=div(wide(1),root(tangentSquared));
        direction={store(mul(wide(direction.x),inverse)),store(mul(wide(direction.y),inverse)),
            store(mul(inverse,wide(direction.z)))};
        Vec3 vn=saved;
        const Vector savedV=load(vn);
        const Real vv=add(mul(savedV.z,savedV.z),
            add(mul(savedV.y,savedV.y),mul(savedV.x,savedV.x)));
        if (!less(wide(std::fabs(store(sub(vv,wide(1))))),wide(FLT_EPSILON))) {
            if (!less(bf2x87::abs(vv),wide(FLT_EPSILON))) {
                const Real iv=div(wide(1),root(vv));
                vn={store(mul(wide(vn.x),iv)),store(mul(wide(vn.y),iv)),store(mul(iv,wide(vn.z)))};
            } else vn={0,0,0};
        }
        const Real d=add(add(mul(wide(normal.y),wide(vn.y)),mul(wide(normal.x),wide(vn.x))),
            mul(wide(normal.z),wide(vn.z)));
        const Real scaledFriction=mul(sub(wide(1),mul(mul(d,d),d)),wide(friction));
        store(scaledFriction);
        friction=store(mul(scaledFriction,wide(frictionScale)));
    }
    const Real bounce=add(mul(wide(elasticity),wide(elasticityScale)),wide(1));
    const Real scale=mul(s,bounce);
    store(bounce);
    const Vector sliding{mul(wide(friction),wide(direction.x)),mul(wide(friction),wide(direction.y)),
        mul(wide(friction),wide(direction.z))};
    stored(sliding);
    const Vector combined{add(sliding.x,wide(normal.x)),add(sliding.y,wide(normal.y)),
        add(sliding.z,wide(normal.z))};
    stored(combined);
    const Vector impulse{mul(combined.x,scale),mul(combined.y,scale),mul(scale,combined.z)};
    Vec3 result=stored(impulse);
    const Real impulseSquared=squared(impulse);
    if (greater(impulseSquared,mul(wide(maximum),wide(maximum)))) {
        const Real k=root(div(wide(maximum),impulseSquared));
        result={store(mul(wide(result.x),k)),store(mul(wide(result.y),k)),store(mul(k,wide(result.z)))};
    }
    return result;
}
} } } }
#endif
