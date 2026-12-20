// [INFERRED] Shared placement for the dedicated ELF soldier-contact expressions.
#pragma once
#include "DragArithmetic.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace soldier_contact_arithmetic {
using namespace bf2x87;
using Vector = drag_arithmetic::Vector;
inline Vector load(const Vec3& v) { return {wide(v.x),wide(v.y),wide(v.z)}; }
inline Vec3 stored(const Vector& v) { return {store(v.x),store(v.y),store(v.z)}; }
inline Vector difference(const Vec3& a,const Vec3& b)
{ return {sub(wide(a.x),wide(b.x)),sub(wide(a.y),wide(b.y)),sub(wide(a.z),wide(b.z))}; }
inline Real squaredXYZ(const Vector& v)
{ return add(add(mul(v.x,v.x),mul(v.y,v.y)),mul(v.z,v.z)); }
// ELF 08379941..08379A08 / 08379A16..08379A93 and 0837A106..0837A194.
inline Vector rotated(const float* m,const Vector& p)
{
    return {add(add(mul(wide(m[4]),p.y),mul(wide(m[0]),p.x)),mul(wide(m[8]),p.z)),
        add(mul(wide(m[9]),p.z),add(mul(wide(m[5]),p.y),mul(wide(m[1]),p.x))),
        add(mul(p.z,wide(m[10])),add(mul(p.y,wide(m[6])),mul(p.x,wide(m[2]))))};
}
inline Vector translated(const Vector& v,const Vec3& p)
{ return {add(v.x,wide(p.x)),add(v.y,wide(p.y)),add(v.z,wide(p.z))}; }
inline Vector transformed(const float* m,const Vec3& p)
{ return translated(rotated(m,load(p)),{m[12],m[13],m[14]}); }
// ELF 08378BC0..08378C71 / 08379886..083798E3. Only |sq-1| spills before its test.
inline Vec3 travelDirection(const Vec3& travel)
{
    const Real sq=squaredXYZ(load(travel));
    const Real epsilon=wide(0.00000011920929f);
    if (greater(epsilon,bf2x87::abs(wide(store(sub(sq,wide(1))))))) return travel;
    if (greater(epsilon,bf2x87::abs(sq))) return {0,0,0};
    const Real inverse=div(wide(1),drag_arithmetic::root(sq));
    return {store(mul(wide(travel.x),inverse)),store(mul(wide(travel.y),inverse)),
        store(mul(wide(travel.z),inverse))};
}
// ELF 08378D33..08378D47 / 08377E08..08377E2D: product + base, then position.
inline float sampleHeight(float position,int index,float step,float base)
{ return store(add(wide(position),add(mul(wide(static_cast<float>(index)),wide(step)),wide(base)))); }
// ELF 08378D56..08378DDA: retain the start and end expressions until their difference.
inline void sweep(const Vec3& sample,const Vec3& extension,const Vec3& travel,
                  Vec3& start,Vec3& direction)
{
    const Vector s=difference(sample,extension);
    start=stored(s);
    direction={store(sub(add(s.x,wide(travel.x)),s.x)),
        store(sub(add(s.y,wide(travel.y)),s.y)),store(sub(add(s.z,wide(travel.z)),s.z))};
}
} } } }
#endif
