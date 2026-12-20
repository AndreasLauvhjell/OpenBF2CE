// Plane transforms and intersection queries.

#include "Plane3.h"
#include "Mat4.h"
#include "../Physics/ResponseArithmetic.h"

// static init: ELF 0x49C1D0, 0x49C230, 0x49C260 (std::__ioinit).
#include <iostream>

namespace dice {
namespace hfe {

// ELF 0x49BDA0; engine ELF 0x83B8110.
// n' = R * n (the 3x3, row-vector form: n'.x = m0*nx + m4*ny + m8*nz ...);
// the plane's point p = -n * d goes through the full affine (R * p + t, t = m12..m14) and
// d' = -(n' . p').
Plane3 Plane3::transform(const Plane3& plane, const Mat4& m)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B8110..083B8239; libaidll 0049BDA0..0049BED6.
    using namespace world::response_arithmetic;
    const Real distance=wide(plane.d);
    const Vec3 point{store(mul(-wide(plane.normal.x),distance)),
        store(mul(-wide(plane.normal.y),distance)),store(mul(-wide(plane.normal.z),distance))};
    Plane3 result;
    result.normal=stored(rotate(m,plane.normal));
    const Vector transformed=world::response_arithmetic::transform(m,point);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile Real offset=-dot(transformed,load(result.normal));
#else
    const Real offset=-dot(transformed,load(result.normal));
#endif
    result.d=store(offset);
    return result;
#else
    const float nx = plane.normal.x, ny = plane.normal.y, nz = plane.normal.z;
    const float px = -nx * plane.d, py = -ny * plane.d, pz = -nz * plane.d;   // a point on the plane
    Plane3 r;
    r.normal.x = m.m[4] * ny + m.m[0] * nx + m.m[8] * nz;
    r.normal.y = m.m[9] * nz + (m.m[5] * ny + m.m[1] * nx);
    r.normal.z = nz * m.m[10] + (ny * m.m[6] + nx * m.m[2]);
    r.d = -((pz * m.m[10] + py * m.m[6] + px * m.m[2] + m.m[14]) * r.normal.z
          + (m.m[9] * pz + m.m[5] * py + m.m[1] * px + m.m[13]) * r.normal.y
          + (m.m[4] * py + m.m[0] * px + m.m[8] * pz + m.m[12]) * r.normal.x);
    return r;
#endif
}

// ELF 0x49BEE0; engine ELF 0x83B8240.
void Plane3::projectVector(const Vec3& v, Vec3& out)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B8240..083B8351; libaidll 0049BEE0..0049C01C.
    using namespace bf2x87;
    const Real nx=wide(normal.x),ny=wide(normal.y),nz=wide(normal.z);
    const Real xx=wide(store(mul(nx,nx))),yy=mul(ny,ny),zz=mul(nz,nz);
    const Real diagonalX=wide(store(add(yy,zz))),diagonalY=add(zz,xx);
    const Real diagonalZ=wide(store(add(yy,xx)));
    const Real xy=mul(-nx,ny),xz=mul(-nx,nz),yz=mul(-ny,nz);
    const Real vx=wide(v.x),vy=wide(v.y),vz=wide(v.z);
    const float first=store(mul(diagonalX,vx));
    const float second=store(add(mul(xy,vy),wide(first)));
    const float x=store(add(mul(xz,vz),wide(second)));
    const Real y=add(mul(yz,vz),add(mul(diagonalY,vy),mul(xy,vx)));
    const Real last=mul(vz,diagonalZ);
    const Real z=add(add(mul(vy,yz),mul(vx,xz)),last);
    store(last);
    out.x=x;
    out.y=store(y);
    out.z=store(z);
#else
    const float nx = normal.x, ny = normal.y, nz = normal.z;
    const float xx = nx * nx, yy = ny * ny, zz = nz * nz;
    const float xy = -nx * ny, xz = -nx * nz, yz = -ny * nz;
    const float vx = v.x, vy = v.y, vz = v.z;
    // No normalization: the projection is scaled by the squared normal length.
    const float x = vx * (yy + zz) + vy * xy + vz * xz;
    const float y = xy * vx + vy * (zz + xx) + vz * yz;
    const float z = xz * vx + vy * yz + vz * (xx + yy);
    out.x = x;
    out.y = y;
    out.z = z;
#endif
}

// ELF 0x49C020; engine ELF 0x83B8360. The body constructs one point on the plane as
// `-normal * d`, intersects the infinite line, records whether the parameter lies in [0, 1], and
// returns true for every non-parallel line. The range flag does not control the return value.
// On a parallel line neither output is written.
bool Plane3::intersectLine(const Vec3& a, const Vec3& b, Vec3& out, bool& insideSegment)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B8360..083B84E0; libaidll 0049C020..0049C1CC.
    using namespace world::response_arithmetic;
    const Vec3 point=stored(times(load(normal),-wide(d)));
    const Vector delta=difference(b,a);
    stored(delta);
    const Real denominator=dot(delta,load(normal));
    if (denominator==wide(0)) return false;
    const Vector offset=difference(point,a);
    stored(offset);
    const Real amount=div(dot(load(normal),offset),denominator);
    insideSegment=greaterEqual(amount,wide(0)) && greaterEqual(wide(1),amount);
    const Vector step=times(difference(b,a),amount);
    stored(step);
    const Vector result=plus(load(a),step);
    stored(result);
    out=stored(result);
    return true;
#else
    Vec3 pointOnPlane;
    pointOnPlane.x = -d * normal.x;
    pointOnPlane.y = -d * normal.y;
    pointOnPlane.z = -d * normal.z;

    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float dz = b.z - a.z;
    const float denominator = dx * normal.x + dz * normal.z + dy * normal.y;
    if (denominator == 0.0f)
        return false;

    const float amount = ((pointOnPlane.x - a.x) * normal.x
                        + (pointOnPlane.z - a.z) * normal.z
                        + (pointOnPlane.y - a.y) * normal.y) / denominator;
    insideSegment = amount >= 0.0f && amount <= 1.0f;
    out.x = a.x + dx * amount;
    out.y = a.y + dy * amount;
    out.z = a.z + dz * amount;
    return true;
#endif
}

// ELF 0x493FD0; engine ELF 0x83B0B50. Originally emitted in Frustum.cpp.
Vec3 intersect(const Plane3& p1, const Plane3& p2, const Plane3& p3)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B0B50..083B0C9D; AI 00493FD0..0049412A: no intermediate stores.
    using namespace bf2x87;
    const Real n1x=wide(p1.normal.x),n1y=wide(p1.normal.y),n1z=wide(p1.normal.z);
    const Real n2x=wide(p2.normal.x),n2y=wide(p2.normal.y),n2z=wide(p2.normal.z);
    const Real n3x=wide(p3.normal.x),n3y=wide(p3.normal.y),n3z=wide(p3.normal.z);
    const Real d1=-wide(p1.d),d2=-wide(p2.d),d3=-wide(p3.d);
    const Real c1=sub(mul(n3z,n2y),mul(n3y,n2z));
    const Real c2=sub(mul(n3x,n2z),mul(n3z,n2x));
    const Real c3=sub(mul(n3y,n2x),mul(n3x,n2y));
    const Real x=add(mul(sub(mul(n1z,n3y),mul(n1y,n3z)),d2),mul(c1,d1));
    const Real y=add(mul(sub(mul(n1x,n3z),mul(n1z,n3x)),d2),mul(c2,d1));
    const Real z=add(mul(sub(mul(n1y,n3x),mul(n1x,n3y)),d2),mul(d1,c3));
    const Real nx=add(mul(sub(mul(n2z,n1y),mul(n2y,n1z)),d3),x);
    const Real ny=add(mul(sub(mul(n2x,n1z),mul(n2z,n1x)),d3),y);
    const Real nz=add(z,mul(sub(mul(n2y,n1x),mul(n2x,n1y)),d3));
    const Real determinantX=sub(mul(n3z,n2y),mul(n3y,n2z));
    const Real determinantY=sub(mul(n3x,n2z),mul(n3z,n2x));
    const Real determinantZ=sub(mul(n3y,n2x),mul(n3x,n2y));
    const Real inverse=div(wide(1),add(add(mul(determinantY,n1y),mul(determinantX,n1x)),mul(determinantZ,n1z)));
    return {store(mul(nx,inverse)),store(mul(ny,inverse)),store(mul(nz,inverse))};
#else
    const float n1x = p1.normal.x, n1y = p1.normal.y, n1z = p1.normal.z;
    const float n2x = p2.normal.x, n2y = p2.normal.y, n2z = p2.normal.z;
    const float n3x = p3.normal.x, n3y = p3.normal.y, n3z = p3.normal.z;
    const float md1 = -p1.d, md2 = -p2.d, md3 = -p3.d;
    const float v9  = (n1z * n3y - n1y * n3z) * md2 + (n3z * n2y - n3y * n2z) * md1;
    const float v10 = (n1x * n3z - n1z * n3x) * md2 + (n3x * n2z - n3z * n2x) * md1;
    const float v11 = (n1y * n3x - n1x * n3y) * md2 + md1 * (n3y * n2x - n3x * n2y);
    const float inv = 1.0f / ((n3x * n2z - n3z * n2x) * n1y
                            + (n3z * n2y - n3y * n2z) * n1x
                            + (n3y * n2x - n3x * n2y) * n1z);
    Vec3 r;
    r.x = ((n2z * n1y - n2y * n1z) * md3 + v9) * inv;
    r.y = ((n2x * n1z - n2z * n1x) * md3 + v10) * inv;
    r.z = (v11 + (n2y * n1x - n2x * n1y) * md3) * inv;
    return r;
#endif
}

} // namespace hfe
} // namespace dice
