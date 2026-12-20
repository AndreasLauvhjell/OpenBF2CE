// [INFERRED] Shared placement for the dedicated ELF wind-affector arithmetic.
#pragma once
#include "../../Physics/DragArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace wind_arithmetic {
using namespace bf2x87;
using Vector=drag_arithmetic::Vector;
inline Vector difference(const Vec3& a,const Vec3& b)
{ return {sub(wide(a.x),wide(b.x)),sub(wide(a.y),wide(b.y)),sub(wide(a.z),wide(b.z))}; }
inline Vec3 stored(const Vector& v) { return {store(v.x),store(v.y),store(v.z)}; }
// ELF 082B433F..082B4398 and 082B404F..082B40AA.
inline Vec3 rotated(const float* m,const Vec3& p)
{
    return {store(add(add(mul(wide(m[4]),wide(p.y)),mul(wide(m[0]),wide(p.x))),mul(wide(m[8]),wide(p.z)))),
        store(add(mul(wide(m[9]),wide(p.z)),add(mul(wide(m[5]),wide(p.y)),mul(wide(m[1]),wide(p.x))))),
        store(add(mul(wide(p.z),wide(m[10])),add(mul(wide(p.y),wide(m[6])),mul(wide(p.x),wide(m[2])))))};
}
inline Real squared(const Vector& v)
{ return add(mul(v.z,v.z),add(mul(v.y,v.y),mul(v.x,v.x))); }
// ELF 082B4434..082B444C: unordered selects one; FSTS of the factor leaves it live.
inline Real factor(Real ratio) { return sub(wide(1),greater(wide(1),ratio) ? ratio : wide(1)); }
// ELF 082B43B7..082B4432 and 082B451A..082B4593: unspilled differences and falloff square.
inline Real attenuation(const Vec3& position,const Vec3& centre,float falloff)
{ return factor(div(wind_arithmetic::squared(difference(centre,position)),mul(wide(falloff),wide(falloff)))); }
// ELF 082B44AA..082B45BD and 082B41C0..082B42C4.
// Near-unit and near-zero arms retain live lanes; the scale arm reloads stored lanes.
inline Vector normalised(const Vector& v,Real sq)
{
    const Real epsilon=wide(0.00000011920929f);
    if (greater(epsilon,bf2x87::abs(wide(store(sub(sq,wide(1))))))) return v;
    if (greater(epsilon,bf2x87::abs(sq))) return {wide(0),wide(0),wide(0)};
    const Vec3 saved=stored(v);
    const Real inverse=div(wide(1),drag_arithmetic::root(sq));
    return {wide(store(mul(wide(saved.x),inverse))),wide(store(mul(wide(saved.y),inverse))),
        wide(store(mul(inverse,wide(saved.z))))};
}
// ELF 082B4111..082B4119: the initial position differences remain live for the dot.
inline Real axialDistance(const Vector& delta,const Vec3& axis)
{ return add(mul(delta.z,wide(axis.z)),add(mul(delta.y,wide(axis.y)),mul(delta.x,wide(axis.x)))); }
inline Vector radial(const Vec3& delta,const Vec3& axis,Real axial)
{ return {sub(wide(delta.x),mul(wide(axis.x),axial)),sub(wide(delta.y),mul(wide(axis.y),axial)),
    sub(wide(delta.z),mul(axial,wide(axis.z)))}; }
// ELF 082B4178..082B4195: (x*x+y*y)+z*z stays live for the radius test.
inline Real radialSquared(const Vector& v)
{ return add(add(mul(v.x,v.x),mul(v.y,v.y)),mul(v.z,v.z)); }
// ELF 082B419B..082B41C6: the selected blend spills before normalization.
inline float blend(Real sq,Real falloffSq)
{
    const Real ratio=add(div(sq,falloffSq),wide(0.2f));
    return store(greater(wide(1),ratio) ? ratio : wide(1));
}
// ELF 082B4223..082B4287: the complement and both products remain live until the sum store.
inline Vec3 blended(const Vector& radial,const Vec3& axis,float blend)
{
    const Real other=sub(wide(1),wide(blend));
    return {store(add(mul(radial.x,wide(blend)),mul(wide(axis.x),other))),
        store(add(mul(radial.y,wide(blend)),mul(wide(axis.y),other))),
        store(add(mul(radial.z,wide(blend)),mul(other,wide(axis.z))))};
}
} } } }
#endif
