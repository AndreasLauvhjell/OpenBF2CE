// [INFERRED] Shared placement for dedicated zipline ray and movement expressions.
#pragma once
#include "TraversalArithmetic.h"
#include "../../../Math/Mat4.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace zipline_collision_arithmetic {
using namespace bf2x87;
inline Real squared(const Vec3& p,bool yFirst=false)
{
    const Real x=mul(wide(p.x),wide(p.x)),y=mul(wide(p.y),wide(p.y));
    return add(yFirst ? add(y,x) : add(x,y),mul(wide(p.z),wide(p.z)));
}
// ELF 081D4382..081D4406 / 081D46A1..081D4729: unit difference spills.
inline Vec3 normal(const Vec3& v,bool yFirst=false)
{
    const Real sq=squared(v,yFirst),epsilon=wide(0.00000011920929f);
    if (greater(epsilon,bf2x87::abs(wide(store(sub(sq,wide(1))))))) return v;
    if (greater(epsilon,bf2x87::abs(sq))) return {0,0,0};
    const Real inverse=div(wide(1),traversal_arithmetic::root(sq));
    return {store(mul(wide(v.x),inverse)),store(mul(wide(v.y),inverse)),store(mul(inverse,wide(v.z)))};
}
// ELF 081D3BEA..081D3C6E / 081D4236..081D4277: the object query
// uses Z + (Y + X), with a signed float unit-difference copy.
inline Vec3 objectNormal(const Vec3& v)
{
    const Real x=wide(v.x),y=wide(v.y),z=wide(v.z);
    const Vec3 saved{store(x),store(y),store(z)};
    const Real square=add(mul(z,z),add(mul(y,y),mul(x,x)));
    if(quietGreater(wide(FLT_EPSILON),bf2x87::abs(wide(store(sub(square,wide(1)))))))return saved;
    if(quietGreater(wide(FLT_EPSILON),bf2x87::abs(square)))return {0,0,0};
    const Real inverse=div(wide(1),rootFloat(square)); // ELF SQRTF 081D426A
    return {store(mul(wide(saved.x),inverse)),store(mul(wide(saved.y),inverse)),store(mul(inverse,wide(saved.z)))};
}
// ELF 081D3FB9..081D402D: copied positions and differences do not replace
// the live differences in the norm; test the float-stored root for unordered.
inline float objectDistance(const Vec3& start,const Vec3& position)
{
    const Real px=wide(position.x),py=wide(position.y),pz=wide(position.z);
    store(px);store(py);store(pz);
    const Real x=sub(wide(start.x),px),y=sub(wide(start.y),py),z=sub(wide(start.z),pz);
    store(x);store(y);store(z);
    const Real square=add(mul(z,z),add(mul(y,y),mul(x,x)));
    const float result=store(squareRoot(square));
    return std::isnan(result)?store(wide(::sqrtf(store(square)))):result; // ELF SQRTF 081D40CF
}
// ELF 081D461D..081D4685: endpoint snapshots pass through FLDS/FSTPS.
inline Vec3 snapshot(const Vec3& value)
{return {store(wide(value.x)),store(wide(value.y)),store(wide(value.z))};}
// ELF 081D4647..081D46A1: the discarded first root consumes live differences;
// the normalization that follows reloads their float copies.
inline Vec3 animationDirection(const Vec3& end,const Vec3& start)
{
    const Real x=sub(wide(end.x),wide(start.x)),y=sub(wide(end.y),wide(start.y)),z=sub(wide(end.z),wide(start.z));
    const Vec3 saved{store(x),store(y),store(z)};
    (void)traversal_arithmetic::root(add(add(mul(y,y),mul(x,x)),mul(z,z))); // ELF SQRTF 081D4CA2
    return normal(saved,true); // ELF SQRTF 081D4C8F
}
// ELF 081D4891..081D48EB: use the early endpoint snapshot after position callbacks.
inline Real animationDistance(const Vec3& end,const Vec3& position)
{
    const Real x=sub(wide(end.x),wide(position.x)),y=sub(wide(end.y),wide(position.y)),z=sub(wide(end.z),wide(position.z));
    store(x);store(y);store(z);
    return traversal_arithmetic::root(add(add(mul(y,y),mul(x,x)),mul(z,z))); // ELF SQRTF 081D4C15
}
// ELF 081D4340..081D437C: preserve multiplication by the zero down lanes.
inline Vec3 down(float height)
{ return {store(mul(wide(height),wide(0))),store(mul(wide(height),wide(-1))),store(mul(wide(height),wide(0)))}; }
// ELF 081D4453..081D44A6: add then subtract without an intervening store.
inline Vec3 terrainEnd(const Vec3& p,const Vec3& down,const Vec3& axis)
{ return {store(sub(add(wide(down.x),wide(p.x)),wide(axis.x))),
    store(sub(add(wide(down.y),wide(p.y)),wide(axis.y))),store(sub(add(wide(down.z),wide(p.z)),wide(axis.z)))}; }
// ELF 081D47A3..081D4857: dot, acceleration and timestep products remain live.
inline void advance(Vec3& motion,const Vec3& d,float dt)
{
    const Real slope=bf2x87::abs(add(add(mul(wide(0),wide(d.x)),mul(wide(0.98000002f),wide(d.y))),mul(wide(0),wide(d.z))));
    const Real x=mul(wide(d.x),slope),y=mul(slope,wide(d.y)),z=mul(wide(d.z),slope);
    store(x);store(y);store(z);
    const Real dx=mul(x,wide(dt)),dy=mul(y,wide(dt)),dz=mul(z,wide(dt));
    store(dx);store(dy);store(dz);
    motion={store(add(dx,wide(motion.x))),store(add(dy,wide(motion.y))),store(add(dz,wide(motion.z)))};
}
// ELF 081D4A44..081D4B25: quiet matrix lanes 7/11 and use fresh motion
// after the transform callback, with the earlier raw position snapshot.
inline Mat4 animationTranslation(const Mat4& matrix,const Vec3& motion,const Vec3& current)
{
    Mat4 result=matrix;result.m[7]=store(wideQuiet(matrix.m[7]));result.m[11]=store(wideQuiet(matrix.m[11]));
    const Real x=add(wide(motion.x),wide(current.x)),y=add(wide(motion.y),wide(current.y)),z=add(wide(motion.z),wide(current.z));
    store(x);store(y);store(z);
    result.m[12]=store(x);result.m[13]=store(y);result.m[14]=store(z);return result;
}
// ELF 081D4110..081D41C2: the saved ray origin does not narrow its direction.
inline void fallback(const Vec3& p,const Vec3& axis,const Vec3& down,Vec3& from,Vec3& direction)
{
    float* out=&from.x; float* delta=&direction.x;
    const float* pos=&p.x; const float* n=&axis.x; const float* d=&down.x;
    for (int i=0;i<3;++i) {
        const Real product=mul(wide(n[i]),wide(0.1f)); store(product);
        const Real start=sub(wide(pos[i]),product); out[i]=store(start);
        const Real difference=sub(start,wide(pos[i])); store(difference);
        delta[i]=store(add(difference,wide(d[i])));
    }
}
} } } }
#endif
