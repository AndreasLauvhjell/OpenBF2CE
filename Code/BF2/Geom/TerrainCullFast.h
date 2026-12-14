// [CHOSEN, not recovered] Faster form of the mode-3 terrain culler's box/plane test (004H).
//
// Retail (RendDX9 0x100E59A0) evaluates all 8 box corners against each frustum plane and only uses whether
// 0, 8 or some of them are in front. Two corners give the same answer: the one farthest along the plane
// normal and the one opposite. Each is evaluated with cornerPlane() and its own corner index, so its rounding
// is the retail one. A value closer to zero than the margin is left to the full 8-corner test, so the result
// is the same as retail's in every case.
// Switch: openbf2.perf.cache.cullcorners 0|1 (Core/PerfCache.h); verify mode runs both and counts differences.

#ifndef GEOM_TERRAINCULLFAST_H
#define GEOM_TERRAINCULLFAST_H

#include "QuadPatch.h"
#include "TerrainArithmetic.h"

namespace dice {
namespace hfe {
namespace geom {
namespace terraincull {

// Well above the rounding error of a float plane sum at terrain coordinates (under 0.01 at 4 km).
const float kMargin = 0.05f;

// Returns 8 (all corners in front), 0 (none), 1 (some) or -1 (too close to a plane: count all corners).
inline int classify(const TerrainAabb& b, const float* p)
{
    // Corner bits: 4 = x is max, 2 = y is max, 1 = z is max.
    const int farCorner = (p[0] >= 0.0f ? 4 : 0) | (p[1] >= 0.0f ? 2 : 0) | (p[2] >= 0.0f ? 1 : 0);
    const int nearCorner = farCorner ^ 7;
    const float low = terrainarith::cornerPlane(
        (nearCorner & 4) ? b.max.x : b.min.x, (nearCorner & 2) ? b.max.y : b.min.y,
        (nearCorner & 1) ? b.max.z : b.min.z, p, nearCorner);
    if (low > kMargin)
        return 8;
    const float high = terrainarith::cornerPlane(
        (farCorner & 4) ? b.max.x : b.min.x, (farCorner & 2) ? b.max.y : b.min.y,
        (farCorner & 1) ? b.max.z : b.min.z, p, farCorner);
    if (high < -kMargin)
        return 0;
    if (high > kMargin && low < -kMargin)
        return 1;
    return -1;                                      // near zero, or unordered
}

} // namespace terraincull
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_TERRAINCULLFAST_H
