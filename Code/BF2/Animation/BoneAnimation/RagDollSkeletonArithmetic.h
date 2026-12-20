// [INFERRED] Dedicated skeleton-mapping expression helpers.
#pragma once
#include "RagDollConstraintArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace anim { namespace skeleton_arithmetic {
using namespace constraint_arithmetic;
inline Vector difference(const Vec3& a,const Vec3& b)
{ return {sub(wide(a.x),wide(b.x)),sub(wide(a.y),wide(b.y)),sub(wide(a.z),wide(b.z))}; }
// ELF 0834066F..083406BF: saved differences do not narrow the FSQRT return.
inline Real distance(const Vec3& a,const Vec3& b)
{
    const Vector d=difference(a,b); store(d.x); store(d.y); store(d.z);
    return rootAcross(add(add(mul(d.y,d.y),mul(d.x,d.x)),mul(d.z,d.z)));
}
// ELF 08347676..08347702 / 0834822B..083482C3 / 08348080..08348115.
// Arm normals at 08347BAD..08347ECE sum (Z squared + Y squared) + X squared.
inline Vec3 normal(const Vector& v,bool arm=false)
{
    const Vec3 saved{store(v.x),store(v.y),store(v.z)};
    const Real xx=mul(v.x,v.x),yy=mul(v.y,v.y),zz=mul(v.z,v.z);
    const Real sq=arm ? add(add(zz,yy),xx) : add(zz,add(yy,xx));
    const Real epsilon=wide(0.00000011920929f);
    if (greater(epsilon,bf2x87::abs(sub(sq,wide(1))))) return saved;
    if (greater(epsilon,bf2x87::abs(sq))) return {0,0,0};
    const Real inverse=div(wide(1),rootAcross(sq));
    return {store(mul(wide(saved.x),inverse)),store(mul(wide(saved.y),inverse)),store(mul(inverse,wide(saved.z)))};
}
// ELF 08347FDA..083480AE: only the second difference's Y reloads a spill.
inline Vec3 legNormal(const Vec3& a,const Vec3& b,const Vec3& origin)
{
    const Vector av=difference(a,origin),bv=difference(b,origin);
    store(av.x); store(av.y); store(av.z); store(bv.x); store(bv.z);
    const Real by=wide(store(bv.y));
    return normal({sub(mul(bv.y,av.z),mul(av.y,bv.z)),
        sub(mul(bv.z,av.x),mul(av.z,bv.x)),sub(mul(bv.x,av.y),mul(av.x,by))});
}
// ELF 08347B18..08347BDD / 08347D37..08347DFC: only the first Z
// difference reloads for the Y cross product; the other products stay live.
inline Vec3 armNormal(const Vec3& a,const Vec3& b,const Vec3& origin)
{
    const Vector av=difference(a,origin),bv=difference(b,origin);
    store(av.x); store(av.y); store(bv.x); store(bv.y); store(bv.z);
    const Real az=wide(store(av.z));
    return normal({sub(mul(av.z,bv.y),mul(bv.z,av.y)),
        sub(mul(bv.z,av.x),mul(az,bv.x)),sub(mul(av.y,bv.x),mul(av.x,bv.y))},true);
}
// ELF 08347C20..08347C7E / 08347E40..08347E9C.
inline Vec3 hint(const Vec3& n,const Vec3& d)
{
    return {store(sub(mul(wide(n.y),wide(d.z)),mul(wide(n.z),wide(d.y)))),
        store(sub(mul(wide(n.z),wide(d.x)),mul(wide(d.z),wide(n.x)))),
        store(sub(mul(wide(d.y),wide(n.x)),mul(wide(d.x),wide(n.y))))};
}
// ELF 08348305..08348375: ST0 distance reaches all three products live.
inline Vec3 translate(const Vec3& p,const Vec3& d,Real distance)
{
    const Vector v{mul(wide(d.x),distance),mul(wide(d.y),distance),mul(distance,wide(d.z))};
    store(v.x); store(v.y); store(v.z);
    return {store(add(v.x,wide(p.x))),store(add(v.y,wide(p.y))),store(add(v.z,wide(p.z)))};
}
} } }
#endif
