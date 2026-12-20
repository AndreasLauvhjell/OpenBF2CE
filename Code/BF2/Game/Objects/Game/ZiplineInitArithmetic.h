// [INFERRED] Dedicated ELF zipline-deployment arithmetic.
#pragma once
#include "../../../Physics/DragArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace zipline_init_arithmetic {
using namespace bf2x87;
using Vector=drag_arithmetic::Vector;
inline Vector load(const Vec3& v) { return {wide(v.x),wide(v.y),wide(v.z)}; }
inline Vec3 stored(const Vector& v) { return {store(v.x),store(v.y),store(v.z)}; }
inline Vector difference(const Vec3& a,const Vector& b)
{ return {sub(wide(a.x),b.x),sub(wide(a.y),b.y),sub(wide(a.z),b.z)}; }
inline Real squared(const Vector& v)
{ return add(add(mul(v.y,v.y),mul(v.x,v.x)),mul(v.z,v.z)); }
inline Real endpointSquared(const Vec3& v)
{ return add(mul(-wide(v.z),-wide(v.z)),add(mul(-wide(v.y),-wide(v.y)),mul(-wide(v.x),-wide(v.x)))); }
// ELF 081CE353..081CE3ED / 081CE611..081CE6B1: length uses live differences;
// the unit and zero tests use live length and a stored near-one difference.
inline Vec3 normalised(Vec3 saved,Real sq,Real* across=nullptr)
{
    const Real epsilon=wide(0.00000011920929f);
    if (greater(epsilon,bf2x87::abs(wide(store(sub(sq,wide(1))))))) return saved;
    if (greater(epsilon,bf2x87::abs(sq))) return {0,0,0};
    Real root=squareRoot(sq);
    if (isNaN(root)) {
        if (across) *across=wide(store(*across));
        root=wide(::sqrtf(store(sq)));
    }
    const Real inverse=div(wide(1),root);
    return {store(mul(wide(saved.x),inverse)),store(mul(wide(saved.y),inverse)),
        store(mul(inverse,wide(saved.z)))};
}
inline Vec3 direction(const Vec3& endpoint,const Vec3& origin)
{
    const Vector delta=difference(endpoint,load(origin));
    return normalised(stored(delta),zipline_init_arithmetic::squared(delta));
}
// ELF 081CE729..081CE7F0: start lanes stay live for the span despite their member stores.
inline Vector start(const Vec3& translation)
{ return {add(wide(translation.x),wide(0)),add(wide(1.6f),wide(translation.y)),add(wide(0),wide(translation.z))}; }
// ELF 081CE7F4..081CE92D: length precedes normalization of the stored delta;
// only a normalization sqrtf fallback spills that first length.
inline Vec3 midpoint(const Vec3& endpoint,const Vector& liveStart,const Vec3& savedStart,Vec3& axis)
{
    const Vector span=difference(endpoint,liveStart);
    Real length=drag_arithmetic::root(zipline_init_arithmetic::squared(span));
    const Vec3 saved=stored(span);
    axis=normalised(saved,zipline_init_arithmetic::squared(load(saved)),&length);
    const Real half=mul(length,wide(0.5f));
    return {store(add(mul(half,wide(axis.x)),wide(savedStart.x))),
        store(add(mul(wide(axis.y),half),wide(savedStart.y))),
        store(add(mul(half,wide(axis.z)),wide(savedStart.z)))};
}
// ELF 081CE933..081CEA23: a stored root and an otherwise discarded normalization.
inline float scaleLength(const Vec3& endpoint,const Vec3& start)
{
    const Vector delta=difference(endpoint,load(start));
    const float length=store(drag_arithmetic::root(zipline_init_arithmetic::squared(delta)));
    const Vec3 saved=stored(delta);
    normalised(saved,zipline_init_arithmetic::squared(load(saved)));
    return length;
}
// ELF 081CEAFA..081CEB3C: X/Y keep the product live; Z reloads its FSTS copy.
inline Vec3 scaleAxis(const Vec3& axis,float length,float scale,float& savedScale)
{
    const Real live=mul(wide(length),wide(scale));
    savedScale=store(live);
    return {store(mul(live,wide(axis.x))),store(mul(live,wide(axis.y))),
        store(mul(wide(savedScale),wide(axis.z)))};
}
} } } }
#endif
