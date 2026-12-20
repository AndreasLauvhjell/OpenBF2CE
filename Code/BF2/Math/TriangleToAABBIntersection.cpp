// Triangle/aabb separating-axis test without epsilon or degenerate-triangle rejection.
#include "TriangleToAABBIntersection.h"
#include "../Platform/X87Compat.h"
#include <cmath>

namespace dice { namespace hfe {
namespace {

#if DEDICATED && !defined(_MSC_VER)
// Keep FCHS before a later rounded operation, including directed rounding modes.
bf2x87::Real triangleNegative(bf2x87::Real value)
{
#if defined(BF2X87_SOFT_EXTENDED)
    return -value;
#else
    // [CHOSEN, not recovered] Prevent the host compiler folding sign across narrowing.
    volatile bf2x87::Real result=-value; return result;
#endif
}
#endif

// . The caller tests the full integer result before
// materializing bool. PE's register calling convention is compiler-local only.
int planeBoxOverlap(float* normal, float distance, float* halfSize)
{
    float vmin[3], vmax[3];
    for (int axis = 0; axis < 3; ++axis) {
        if (normal[axis] > 0.0f) {
            vmin[axis] = -halfSize[axis];
            vmax[axis] = halfSize[axis];
        } else {
            vmin[axis] = halfSize[axis];
            vmax[axis] = -halfSize[axis];
        }
    }
    // [PLATFORM] PE 68D901..68D939 adds X,Z,Y; ELF 83B8D8E..83B8DC2 adds X,Y,Z.
    // Keep the ordered > rejection followed by >= acceptance (also for NaNs).
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B8D8E..083B8DC6 retains both dot products and distance live.
    using namespace bf2x87;
    const auto distanceAt=[&](const float* corner) {
        return add(add(add(mul(wide(normal[0]),wide(corner[0])),mul(wide(normal[1]),wide(corner[1]))),
                       mul(wide(normal[2]),wide(corner[2]))),wide(distance));
    };
    if (greater(distanceAt(vmin),wide(0))) return 0;
    return greaterEqual(distanceAt(vmax),wide(0));
#elif defined(_WIN32)
    if (normal[0] * vmin[0] + normal[2] * vmin[2] + normal[1] * vmin[1] + distance > 0.0f)
        return 0;
    return normal[0] * vmax[0] + normal[2] * vmax[2] + normal[1] * vmax[1] + distance >= 0.0f;
#else
    if (normal[0] * vmin[0] + normal[1] * vmin[1] + normal[2] * vmin[2] + distance > 0.0f)
        return 0;
    return normal[0] * vmax[0] + normal[1] * vmax[1] + normal[2] * vmax[2] + distance >= 0.0f;
#endif
}

} // anonymous namespace

bool triangleToAABBIntersection(float* center, float* halfSize, float (*triangle)[3])
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 083B8E00..083B960D. The first axis consumes live Y/Z differences;
    // subsequent axes reload their coordinate and edge copies.
    float v[3][3],e[3][3]; Real live[3][3];
    for (int point=0;point<3;++point)
        for (int axis=0;axis<3;++axis) {
            live[point][axis]=sub(wide(triangle[point][axis]),wide(center[axis]));
            v[point][axis]=store(live[point][axis]);
        }
    for (int axis=0;axis<3;++axis) live[0][axis]=wide(v[0][axis]);
    Real edgeY=sub(live[1][1],live[0][1]),edgeZ=sub(live[1][2],live[0][2]);
    for (int axis=0;axis<3;++axis) {
        e[0][axis]=store(sub(live[1][axis],live[0][axis]));
        e[1][axis]=store(sub(live[2][axis],live[1][axis]));
        e[2][axis]=store(sub(live[0][axis],live[2][axis]));
    }
    const auto overlaps=[](Real first,Real second,Real radius) {
        const bool ascending=less(first,second);
        const Real minimum=ascending?first:second,maximum=ascending?second:first;
        return !greater(minimum,radius) && !greater(-radius,maximum);
    };
    Real absZ=bf2x87::abs(edgeZ);
    const Real absY=wide(std::fabs(e[0][1]));
    if (!overlaps(sub(mul(wide(v[0][1]),edgeZ),mul(wide(v[0][2]),edgeY)),
        sub(mul(live[2][1],edgeZ),mul(live[2][2],edgeY)),
        add(mul(absZ,wide(halfSize[1])),mul(absY,wide(halfSize[2]))))) return false;
    for (int edge=0;edge<3;++edge) {
        const Real ex=wide(e[edge][0]),ey=wide(e[edge][1]),ez=wide(e[edge][2]);
        const Real ax=wide(std::fabs(e[edge][0])),ay=wide(std::fabs(e[edge][1])),az=wide(std::fabs(e[edge][2]));
        const int second=edge==2?1:2;
        if (edge && !overlaps(sub(mul(ez,wide(v[0][1])),mul(ey,wide(v[0][2]))),
            sub(mul(ez,wide(v[second][1])),mul(ey,wide(v[second][2]))),
            add(mul(az,wide(halfSize[1])),mul(ay,wide(halfSize[2]))))) return false;
        // Y projections are compiled as addition with a negated edge component.
        if (!overlaps(add(mul(triangleNegative(ez),wide(v[0][0])),mul(ex,wide(v[0][2]))),
            add(mul(ex,wide(v[second][2])),mul(triangleNegative(ez),wide(v[second][0]))),
            add(mul(edge==0?absZ:az,wide(halfSize[0])),mul(ax,wide(halfSize[2]))))) return false;
        const int firstZ=edge==1?0:2;
        if (!overlaps(sub(mul(ey,wide(v[firstZ][0])),mul(ex,wide(v[firstZ][1]))),
            sub(mul(ey,wide(v[1][0])),mul(ex,wide(v[1][1]))),
            add(mul(ay,wide(halfSize[0])),mul(ax,wide(halfSize[1]))))) return false;
    }
    for (int axis=0;axis<3;++axis) {
        const Real a=wide(v[0][axis]),b=wide(v[1][axis]),c=wide(v[2][axis]);
        Real low=greater(a,b)?b:a,high=greater(b,a)?b:a;
        if (greater(low,c)) low=c;
        if (greater(c,high)) high=c;
        if (greater(low,wide(halfSize[axis])) || greater(-wide(halfSize[axis]),high)) return false;
    }
    const Real nx=sub(mul(wide(e[1][2]),wide(e[0][1])),mul(wide(e[1][1]),wide(e[0][2])));
    const Real ny=sub(mul(wide(e[1][0]),wide(e[0][2])),mul(wide(e[1][2]),wide(e[0][0])));
    const Real nz=sub(mul(wide(e[1][1]),wide(e[0][0])),mul(wide(e[1][0]),wide(e[0][1])));
    float normal[]={store(nx),store(ny),store(nz)};
    const float distance=store(triangleNegative(add(add(mul(nx,wide(v[0][0])),mul(ny,wide(v[0][1]))),mul(nz,wide(v[0][2])))));
    return planeBoxOverlap(normal,distance,halfSize)!=0;
#else
    float v0[3], v1[3], v2[3], e0[3], e1[3], e2[3];
    for (int axis = 0; axis < 3; ++axis) {
        v0[axis] = triangle[0][axis] - center[axis];
        v1[axis] = triangle[1][axis] - center[axis];
        v2[axis] = triangle[2][axis] - center[axis];
    }
    for (int axis = 0; axis < 3; ++axis) {
        e0[axis] = v1[axis] - v0[axis];
        e1[axis] = v2[axis] - v1[axis];
        e2[axis] = v0[axis] - v2[axis];
    }

    // [CHOSEN source factoring] Shared projection overlap test; preserve strict comparison order.
    // Z12 compares p2 with p1.
    const auto overlaps = [](float first, float second, float radius) {
        float minimum, maximum;
        if (first < second) { minimum = first; maximum = second; }
        else { minimum = second; maximum = first; }
        return !(minimum > radius || -radius > maximum);
    };

    float fex = std::fabs(e0[0]);
    float fey = std::fabs(e0[1]);
    float fez = std::fabs(e0[2]);
    if (!overlaps(e0[2]*v0[1] - e0[1]*v0[2], e0[2]*v2[1] - e0[1]*v2[2],
                  fez*halfSize[1] + fey*halfSize[2])) return false;
    if (!overlaps(e0[0]*v0[2] - e0[2]*v0[0], e0[0]*v2[2] - e0[2]*v2[0],
                  fex*halfSize[2] + fez*halfSize[0])) return false;
    if (!overlaps(e0[1]*v2[0] - e0[0]*v2[1], e0[1]*v1[0] - e0[0]*v1[1],
                  fex*halfSize[1] + fey*halfSize[0])) return false;

    fex = std::fabs(e1[0]);
    fey = std::fabs(e1[1]);
    fez = std::fabs(e1[2]);
    if (!overlaps(e1[2]*v0[1] - e1[1]*v0[2], e1[2]*v2[1] - e1[1]*v2[2],
                  fez*halfSize[1] + fey*halfSize[2])) return false;
    if (!overlaps(e1[0]*v0[2] - e1[2]*v0[0], e1[0]*v2[2] - e1[2]*v2[0],
                  fex*halfSize[2] + fez*halfSize[0])) return false;
    if (!overlaps(e1[1]*v0[0] - e1[0]*v0[1], e1[1]*v1[0] - e1[0]*v1[1],
                  fex*halfSize[1] + fey*halfSize[0])) return false;

    fex = std::fabs(e2[0]);
    fey = std::fabs(e2[1]);
    fez = std::fabs(e2[2]);
    if (!overlaps(e2[2]*v0[1] - e2[1]*v0[2], e2[2]*v1[1] - e2[1]*v1[2],
                  fez*halfSize[1] + fey*halfSize[2])) return false;
    if (!overlaps(e2[0]*v0[2] - e2[2]*v0[0], e2[0]*v1[2] - e2[2]*v1[0],
                  fex*halfSize[2] + fez*halfSize[0])) return false;
    if (!overlaps(e2[1]*v2[0] - e2[0]*v2[1], e2[1]*v1[0] - e2[0]*v1[1],
                  fex*halfSize[1] + fey*halfSize[0])) return false;

    for (int axis = 0; axis < 3; ++axis) {
        float minimum = v0[axis], maximum = v0[axis];
        if (v1[axis] < minimum) minimum = v1[axis];
        if (v1[axis] > maximum) maximum = v1[axis];
        if (v2[axis] < minimum) minimum = v2[axis];
        if (v2[axis] > maximum) maximum = v2[axis];
        if (minimum > halfSize[axis] || -halfSize[axis] > maximum) return false;
    }

    float normal[3] = {
        e1[2]*e0[1] - e1[1]*e0[2],
        e1[0]*e0[2] - e1[2]*e0[0],
        e1[1]*e0[0] - e1[0]*e0[1]
    };
    // [PLATFORM] PE 68DFE6..68DFF9 sums Z,Y,X; ELF 83B958A..83B95B0 sums X,Y,Z.
#if defined(_WIN32)
    const float distance = -(normal[2]*v0[2] + normal[1]*v0[1] + normal[0]*v0[0]);
#else
    const float distance = -(normal[0]*v0[0] + normal[1]*v0[1] + normal[2]*v0[2]);
#endif
    return planeBoxOverlap(normal, distance, halfSize) != 0;
#endif
}

bool triangleToAABBIntersection(const Vec3& boxMin, const Vec3& boxMax,
                                const Vec3& v0, const Vec3& v1, const Vec3& v2)
{
    float triangle[3][3] = {{v0.x, v0.y, v0.z}, {v1.x, v1.y, v1.z}, {v2.x, v2.y, v2.z}};
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B9674..083B96F6: all sums/differences stay live through halving.
    using namespace bf2x87;
    float center[3],halfSize[3];
    for (int axis=0;axis<3;++axis) {
        center[axis]=store(mul(add(wide((&boxMax.x)[axis]),wide((&boxMin.x)[axis])),wide(.5f)));
        halfSize[axis]=store(mul(sub(wide((&boxMax.x)[axis]),wide((&boxMin.x)[axis])),wide(.5f)));
    }
#else
    float center[3] = {(boxMax.x + boxMin.x)*0.5f, (boxMax.y + boxMin.y)*0.5f,
                       (boxMax.z + boxMin.z)*0.5f};
    float halfSize[3] = {(boxMax.x - boxMin.x)*0.5f, (boxMax.y - boxMin.y)*0.5f,
                         (boxMax.z - boxMin.z)*0.5f};
#endif
    return triangleToAABBIntersection(center, halfSize, triangle);
}

} } // dice::hfe
