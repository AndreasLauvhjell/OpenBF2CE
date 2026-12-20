// Sphere, ray, and box intersection helpers.

#include "Intersect.h"
#include "Frustum.h"
#include "Ray3.h"
#include "../Physics/ResponseArithmetic.h"

#include <cfloat>
#include <cmath>
// static init: ELF 0x4963C0, 0x496420, 0x496450 (std::__ioinit).
#include <iostream>

namespace dice {
namespace hfe {

// ELF 0x495E20; engine ELF 0x83B26D0; RendDX9.dll copy PE 0x101C78F0 (unreachable there: no code or
// data references). [PLATFORM] the PE copy forms the denominator as (nz*dz + ny*dy) + nx*dx; the order
// below differs in the last float bit only. An unordered denominator proceeds, as the PE does.
bool findIntersection(const Plane3& plane, const Ray3& ray, Vec3& position)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B26D0..083B27B5: float epsilon test, live denominator and ray step.
    using namespace world::response_arithmetic;
    const Real denominator=dot(load(plane.normal),load(ray.direction));
    if (std::fabs(store(denominator))<FLT_EPSILON) return false;
    const Real amount=div(-add(dot(load(plane.normal),load(ray.origin)),wide(plane.d)),denominator);
    const Vector step=times(load(ray.direction),amount);
    stored(step); // ELF 083B2762..083B276C scratch stores do not pop the products.
    position=stored(plus(load(ray.origin),step));
    return true;
#else
    const float denominator = plane.normal.x * ray.direction.x
                            + plane.normal.y * ray.direction.y
                            + plane.normal.z * ray.direction.z;
    // The ia-32 images proceed for an unordered denominator too.
    if (std::fabs(denominator) < FLT_EPSILON)
        return false;
    const float amount = -(plane.normal.x * ray.origin.x + plane.normal.y * ray.origin.y
                         + plane.normal.z * ray.origin.z + plane.d) / denominator;
    Vec3 result;
    result.x = ray.origin.x + ray.direction.x * amount;
    result.y = ray.origin.y + ray.direction.y * amount;
    result.z = ray.origin.z + ray.direction.z * amount;
    position = result;
    return true;
#endif
}

// ELF 0x495F20; engine ELF 0x83B27C0.
bool intersect(const Frustum& frustum, const LocalBoundingBox& box)
{
    for (int i = 0; i < 6; ++i)
    {
        Vec3 point = {};
        const unsigned int mask = static_cast<unsigned int>(frustum.m_planeOutcodes[i]);
        if (mask <= 7)
        {
            point.x = (mask & 1) ? box.m_max.x : box.m_min.x;
            point.y = (mask & 2) ? box.m_max.y : box.m_min.y;
            point.z = (mask & 4) ? box.m_max.z : box.m_min.z;
        }
        const Plane3& plane = frustum.m_planes[i];
#if DEDICATED && !defined(_MSC_VER)
        // bf2 083B2811..083B2837; libaidll 00495F87..00495FAD.
        using namespace bf2x87;
        const Real d=add(add(add(mul(wide(point.y),wide(plane.normal.y)),
            mul(wide(point.x),wide(plane.normal.x))),mul(wide(point.z),wide(plane.normal.z))),wide(plane.d));
        if (greater(d,wide(0))) return false;
#else
        if (point.x * plane.normal.x + point.y * plane.normal.y
          + point.z * plane.normal.z + plane.d > 0.0f)
            return false;
#endif
    }
    return true;
}

// ELF 0x496180; RendDX9.dll copy PE 0x101C7C00 (unreachable there: no code or data references). Per axis: below the box -> (c - min)^2, above it -> (c - max)^2, inside -> 0.
bool sphereIntersectsAABB(const Vec3& centre, float radius, const Vec3& boxMin, const Vec3& boxMax)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B2A10..083B2A68; libaidll 00496180..004961EB.
    using namespace bf2x87;
    Real distance=wide(0);
    for (int i=0;i<3;++i) {
        const Real c=wide((&centre.x)[i]),lo=wide((&boxMin.x)[i]),hi=wide((&boxMax.x)[i]);
        if (greater(lo,c) || greater(c,hi)) {
            const Real delta=sub(c,greater(lo,c) ? lo : hi);
            distance=add(distance,mul(delta,delta));
        }
    }
    return greaterEqual(mul(wide(radius),wide(radius)),distance);
#else
    const float* c  = &centre.x;
    const float* lo = &boxMin.x;
    const float* hi = &boxMax.x;
    float d = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        if (lo[i] > c[i])
            d += (c[i] - lo[i]) * (c[i] - lo[i]);
        else if (c[i] > hi[i])
            d += (c[i] - hi[i]) * (c[i] - hi[i]);
    }
    return radius * radius >= d;
#endif
}

namespace {

// Intersects per-axis slab intervals, rejecting disjoint near/far ranges.
inline bool slabTest(const Vec3& origin, const Vec3& dir, const float* lo, const float* hi,
                     float& tMin, float& tMax)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B28B0/083B2A70; libaidll 00496010/004961F0.
    // Only the reciprocals spill. JB treats an unordered reciprocal as negative.
    using namespace bf2x87;
    float inverse[3];
    for (int i=0;i<3;++i) inverse[i]=store(div(wide(1),wide((&dir.x)[i])));
    Real nearValue=wide(0),farValue=wide(0);
    for (int i=0;i<3;++i) {
        const Real inv=wide(inverse[i]);
        const bool negative=!greaterEqual(inv,wide(0));
        const Real o=wide((&origin.x)[i]);
        const Real nearAxis=mul(sub(wide(negative ? hi[i] : lo[i]),o),inv);
        const Real farAxis=mul(sub(wide(negative ? lo[i] : hi[i]),o),inv);
        if (i==0) { nearValue=nearAxis; farValue=farAxis; }
        else {
            if (greater(nearValue,farAxis) || greater(nearAxis,farValue)) return false;
            if (greater(nearAxis,nearValue)) nearValue=nearAxis;
            if (greater(farValue,farAxis)) farValue=farAxis;
        }
    }
    const bool withinEnd=greaterEqual(wide(1),nearValue);
    tMin=store(nearValue);
    tMax=store(farValue);
    return withinEnd && greaterEqual(farValue,wide(0));
#else
    const float* o = &origin.x;
    const float* d = &dir.x;
    float inv[3];
    for (int i = 0; i < 3; ++i)
        inv[i] = 1.0f / d[i];                       // no zero guard, as shipped (±inf slabs)

    // x
    float t0, t1;
    if (inv[0] < 0.0f) { t0 = (hi[0] - o[0]) * inv[0]; t1 = (lo[0] - o[0]) * inv[0]; }
    else               { t0 = (lo[0] - o[0]) * inv[0]; t1 = (hi[0] - o[0]) * inv[0]; }
    // y
    float ty0, ty1;
    if (inv[1] < 0.0f) { ty0 = (hi[1] - o[1]) * inv[1]; ty1 = (lo[1] - o[1]) * inv[1]; }
    else               { ty0 = (lo[1] - o[1]) * inv[1]; ty1 = (hi[1] - o[1]) * inv[1]; }
    if (t0 > ty1) return false;
    if (ty0 > t1) return false;
    if (!(ty0 <= t0)) t0 = ty0;                     // t0 = max(t0, ty0) - the ELF's exact test
    if (t1 > ty1)     t1 = ty1;                     // t1 = min(t1, ty1)
    // z
    float tz0, tz1;
    if (inv[2] < 0.0f) { tz0 = (hi[2] - o[2]) * inv[2]; tz1 = (lo[2] - o[2]) * inv[2]; }
    else               { tz0 = (lo[2] - o[2]) * inv[2]; tz1 = (hi[2] - o[2]) * inv[2]; }
    if (t0 > tz1) return false;
    if (tz0 > t1) return false;
    if (!(tz0 <= t0)) t0 = tz0;
    if (t1 > tz1)     t1 = tz1;

    tMin = t0;                                      // written before the range test, as shipped
    tMax = t1;
    if (t0 <= 1.0f)
        return t1 >= 0.0f;
    return false;
#endif
}

} // namespace

// ELF 0x496010; RendDX9.dll copy PE 0x101C7A60 (unreachable there: no code or data references). The
// PE tests each reciprocal with `fcomp 0; test ah, 1; jne`, so a NaN reciprocal takes the negative-slab
// arm there.
bool rayIntersectsAABB(const Vec3& origin, const Vec3& dir, const Vec3& boxMin, const Vec3& boxMax,
                       float& tMin, float& tMax)
{
    return slabTest(origin, dir, &boxMin.x, &boxMax.x, tMin, tMax);
}

// ELF 0x4961F0; RendDX9.dll copy PE 0x101C7CB0 (unreachable there: no code or data references;
// the grown corners are formed first, then the same slab test as PE 0x101C7A60). The box grown by `radius` on all six sides first.
bool rayRadiusIntersectsAABB(const Vec3& origin, const Vec3& dir, float radius,
                             const Vec3& boxMin, const Vec3& boxMax, float& tMin, float& tMax)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    float lo[3],hi[3];
    // bf2 083B2AA0..083B2ADD; libaidll 00496230..0049626D.
    for (int i=0;i<3;++i) lo[i]=store(sub(wide((&boxMin.x)[i]),wide(radius)));
    for (int i=0;i<3;++i) hi[i]=store(add(wide((&boxMax.x)[i]),wide(radius)));
#else
    float lo[3] = { boxMin.x - radius, boxMin.y - radius, boxMin.z - radius };
    float hi[3] = { boxMax.x + radius, boxMax.y + radius, boxMax.z + radius };
#endif
    return slabTest(origin, dir, lo, hi, tMin, tMax);
}

} // namespace hfe
} // namespace dice
