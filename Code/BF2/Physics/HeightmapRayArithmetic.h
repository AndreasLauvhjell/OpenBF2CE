// [INFERRED] Placement of the dedicated heightmap ray's inlined expressions.
#pragma once
#include "DragArithmetic.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace heightmap_ray_arithmetic {
using namespace bf2x87;
inline int increment(int value)
{
    const std::uint32_t word=static_cast<std::uint32_t>(value)+1u;
    int result; std::memcpy(&result,&word,sizeof(result)); return result;
}

// ELF 08380711..08380796: X's bias and midpoint spill; Z stays live.
inline float midpointX(int cell,int span)
{ return store(mul(wide(store(add(wide(static_cast<float>(cell)),wide(0.5f)))),wide(static_cast<float>(span)))); }
inline Real midpointZ(int cell,int span)
{ return mul(add(wide(static_cast<float>(cell)),wide(0.5f)),wide(static_cast<float>(span))); }
// ELF 08380A9F..08380AC1 and the three other diagonal traversal arms.
inline bool crossesAbove(float midpoint,float fromX,float fromZ,float slope,Real splitZ)
{
    const Real z=add(mul(sub(wide(midpoint),wide(fromX)),wide(slope)),wide(fromZ));
    const bool above=!greater(splitZ,z);
    (void)store(z); // FSTP copy after FUCOMI, without changing its branch decision.
    return above;
}

// ELF 0838235E..083823EE, 083825E9..08382667, 08382A7B..08382B21,
// 08382D06..08382D87. The caller supplies live or reloaded differences.
inline void normalize(Vec3& normal,Real nx,Real nz,Real& retained,Real* other=nullptr)
{
    normal.x=store(nx); normal.y=1; normal.z=store(nz);
    const Real nn=add(add(mul(nx,nx),wide(1)),mul(nz,nz));
    const Real epsilon=wide(FLT_EPSILON);
    if (greater(epsilon,bf2x87::abs(wide(store(sub(nn,wide(1))))))) return;
    if (greater(epsilon,bf2x87::abs(nn))) { normal={0,0,0}; return; }
    Real r=squareRoot(nn);
    if (isNaN(r)) {
        retained=wide(store(retained));
        if (other) *other=wide(store(*other));
        r=wide(::sqrtf(store(nn)));
    }
    const Real inverse=div(wide(1),r);
    normal.x=store(mul(wide(normal.x),inverse));
    normal.y=store(mul(wide(normal.y),inverse));
    normal.z=store(mul(inverse,wide(normal.z)));
}

// ELF 083823F0..0838243D and its three copies. The live distance is tested,
// while the later comparison/division reloads the published binary32 distance.
inline bool plane(const Vec3& relative,const Vec3& normal,float& distance)
{
    const Real d=add(add(mul(wide(normal.x),wide(relative.x)),
        mul(wide(relative.y),wide(normal.y))),mul(wide(relative.z),wide(normal.z)));
    distance=store(d);
    return greaterEqual(wide(0),d);
}
// ELF 08382443..08382521 and the three other segment/plane consumers.
inline bool project(const Vec3& from,const Vec3& to,const Vec3& normal,float distance,Vec3& point)
{
    const Real dx=sub(wide(to.x),wide(from.x)),dy=sub(wide(to.y),wide(from.y)),
        dz=sub(wide(to.z),wide(from.z));
    const Real x=mul(wide(normal.x),dx),y=mul(wide(normal.y),dy),z=mul(wide(normal.z),dz);
    (void)store(dx); (void)store(dy); (void)store(dz);
    const Real dot=add(add(x,y),z);
    if (!greater(wide(distance),dot)) return false;
    const Real fraction=div(wide(distance),dot);
    const Real px=mul(dx,fraction),py=mul(dy,fraction),pz=mul(dz,fraction);
    (void)store(px); (void)store(py); (void)store(pz);
    const Real hx=sub(wide(to.x),px),hy=sub(wide(to.y),py),hz=sub(wide(to.z),pz);
    (void)store(hx); (void)store(hy); (void)store(hz);
    point.x=store(hx); point.y=store(hy); point.z=store(hz);
    return true;
}

// ELF 083821F5..08382FF8. Samples are zero-extended byte/word loads, then
// CVTSI2SS; there are no virtual height lookups in this leaf. All planes use
// the same stored endpoint relative to the (cellX+1,h10,cellZ) vertex.
inline bool leaf(int cellX,int cellZ,Vec3 from,Vec3 to,float scaleY,float inverseX,
                 int h00,int h10,int h11,int h01,Vec3& point,Vec3& normal,
                 float& distance,int& insideCount,int& crossingCount)
{
    const float bx=static_cast<float>(cellX),bz=static_cast<float>(cellZ);
    const float fx=store(sub(wide(from.x),wide(bx))),fz=store(sub(wide(from.z),wide(bz)));
    const bool lower=greater(wide(1),add(wide(fx),wide(fz)));
    const Real scale=mul(wide(inverseX),wide(scaleY));
    const float savedScale=store(scale);
    Real a,b;
    float saved10,saved01;
    Real nx,nz;
    if (lower) {
        a=mul(wide(static_cast<float>(h00)),scale);
        b=mul(wide(static_cast<float>(h10)),scale);
        saved10=store(b);
        saved01=store(mul(wide(static_cast<float>(h01)),scale));
        nx=sub(a,b); nz=sub(a,wide(saved01));
    } else {
        saved10=store(mul(wide(static_cast<float>(h10)),scale));
        saved01=store(mul(wide(static_cast<float>(h01)),scale));
        a=mul(wide(static_cast<float>(h11)),scale);
        nx=sub(wide(saved01),a); nz=sub(wide(saved10),a);
        b=nx;
    }
    // 0838230C/08382A23 overwrite fromY's argument slot. ToY has an FSTS copy,
    // so its live product still feeds the endpoint/vertex subtraction.
    from.y=store(mul(wide(inverseX),wide(from.y)));
    const Real endY=mul(wide(to.y),wide(inverseX));
    to.y=store(endY);
    const Vec3 relative{store(sub(wide(to.x),wide(static_cast<float>(increment(cellX))))),
        store(sub(endY,lower ? b : wide(saved10))),store(sub(wide(to.z),wide(bz)))};
    const float savedNz=lower ? 0.0f : store(nz);
    normalize(normal,nx,nz,a,&b);
    const auto inside=[&](Real height) {
        point.x=from.x; point.y=store(height); point.z=from.z;
        insideCount=increment(insideCount);
    };
    const auto crossing=[&]() {
        const bool hit=project(from,to,normal,distance,point);
        if (hit) crossingCount=increment(crossingCount);
        return hit;
    };
    if (plane(relative,normal,distance)) {
        if (!crossing()) {
            if (lower)
                inside(add(add(mul(sub(b,a),wide(fx)),a),mul(sub(wide(saved01),a),wide(fz))));
            else
                inside(add(add(mul(sub(wide(1),wide(fx)),b),a),
                    mul(sub(wide(1),wide(fz)),wide(savedNz))));
        }
        const Real sum=add(sub(wide(point.z),wide(bz)),sub(wide(point.x),wide(bx)));
        if (lower ? greaterEqual(wide(1),sum) : greaterEqual(sum,wide(1))) return true;
    }
    const Real endSum=add(sub(wide(to.x),wide(bx)),sub(wide(to.z),wide(bz)));
    if (lower ? !greaterEqual(endSum,wide(1)) : !less(endSum,wide(1))) return false;

    if (lower) {
        // 08382590..0838260F: h10 remains live, but both second-plane
        // normal differences are stored and reloaded for its squared length.
        a=mul(wide(static_cast<float>(h11)),wide(savedScale));
        const float dx=store(sub(wide(saved01),a)),dz=store(sub(b,a));
        normalize(normal,wide(dx),wide(dz),a);
        if (!plane(relative,normal,distance)) return false;
        if (!crossing())
            inside(add(add(mul(sub(wide(1),wide(fx)),wide(dx)),a),
                mul(sub(wide(1),wide(fz)),wide(dz))));
    } else {
        // 08382CCC..08382D2F: h00 uses the saved scale; its normal
        // differences remain live through the length and inside projection.
        a=mul(wide(static_cast<float>(h00)),wide(savedScale));
        nx=sub(a,wide(saved10)); nz=sub(a,wide(saved01));
        normalize(normal,nx,nz,a);
        if (!plane(relative,normal,distance)) return false;
        if (!crossing()) {
            const Real x=add(mul(sub(wide(saved10),a),wide(fx)),a);
            (void)store(x); // 08382E81 FSTS local-X slot, without narrowing ST0.
            inside(add(x,mul(sub(wide(saved01),a),wide(fz))));
        }
    }
    return true;
}
} } } }
#endif
