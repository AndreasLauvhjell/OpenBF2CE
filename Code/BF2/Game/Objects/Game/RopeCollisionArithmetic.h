// [INFERRED] Dedicated rope-link collision expression helpers.
#pragma once
#include "../../../Physics/DragArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rope_collision_arithmetic {
using namespace drag_arithmetic;
// ELF 08179680..081797B8: time and samples stay live for both ray directions.
inline void samples(const Vec3& a,const Vec3& av,const Vec3& b,const Vec3& bv,int index,
                    Vec3& start,Vec3& end,Vec3& forward,Vec3& backward)
{
    const Real time=div(wide(static_cast<float>(index)),wide(5));
    const float* oldA=&a.x; const float* oldB=&b.x;
    const float* va=&av.x; const float* vb=&bv.x;
    float* sa=&start.x; float* sb=&end.x; float* f=&forward.x; float* r=&backward.x;
    for (int i=0;i<3;++i) {
        const Real da=mul(wide(va[i]),time),db=mul(wide(vb[i]),time);
        store(da); store(db);
        const Real pa=add(da,wide(oldA[i])),pb=add(db,wide(oldB[i]));
        sa[i]=store(pa); sb[i]=store(pb);
        f[i]=store(sub(pb,pa)); r[i]=store(sub(pa,pb));
    }
}
// ELF 081798B0..08179962: sum lanes stay live through the norm. At 0817990E,
// squaredLength-1 spills before fabs; reversing it changes directed-rounding tests.
inline Vec3 normalSum(const Vec3& a,const Vec3& b)
{
    const Vector v{add(wide(a.x),wide(b.x)),add(wide(a.y),wide(b.y)),add(wide(a.z),wide(b.z))};
    Vec3 result{store(v.x),store(v.y),store(v.z)};
    const Real sq=add(mul(v.z,v.z),add(mul(v.y,v.y),mul(v.x,v.x))),epsilon=wide(0.00000011920929f);
    if (greater(epsilon,bf2x87::abs(wide(store(sub(sq,wide(1))))))) return result;
    if (greater(epsilon,bf2x87::abs(sq))) return {0,0,0};
    const Real inverse=div(wide(1),root(sq)); // ELF SQRTF 08179A28
    return {store(mul(wide(result.x),inverse)),store(mul(wide(result.y),inverse)),store(mul(inverse,wide(result.z)))};
}
// ELF 08179A50..08179B40: all offset products survive their FSTS copies.
inline Vec3 offset(const Vec3& p,const Vec3& n)
{
    const Vector d{mul(wide(n.x),wide(0.0001f)),mul(wide(n.y),wide(0.0001f)),mul(wide(n.z),wide(0.0001f))};
    store(d.x); store(d.y); store(d.z);
    return {store(add(d.x,wide(p.x))),store(add(d.y,wide(p.y))),store(add(d.z,wide(p.z)))};
}
// ELF 08179B9C..08179C45: first norm consumes live differences, Z + (X + Y).
inline Real startSquared(const Vec3& p,const Vec3& old)
{
    const Vector d{sub(wide(p.x),wide(old.x)),sub(wide(p.y),wide(old.y)),sub(wide(p.z),wide(old.z))};
    store(d.x); store(d.y); store(d.z);
    return add(mul(d.z,d.z),add(mul(d.x,d.x),mul(d.y,d.y)));
}
// ELF 08179C68..08179C86: the second norm reloads all differences.
inline Real endSquared(const Vec3& v)
{ return add(add(mul(wide(v.x),wide(v.x)),mul(wide(v.y),wide(v.y))),mul(wide(v.z),wide(v.z))); }
} } } }
#endif
