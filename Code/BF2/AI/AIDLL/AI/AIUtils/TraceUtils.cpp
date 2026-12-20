// Pathfinding trace helpers. Evidence: libaidll.so 1.5.3153 (ia-32), see TraceUtils.h.

#include "TraceUtils.h"
#include "../../../../Platform/X87Compat.h"

#include "../Main/IAIPathfinding.h"

#include <cmath>

// <iostream>'s ios_base::Init object is this TU's static initialisation and teardown (ELF
// 0x36AD90, __tcf_0 0x36ADF0, _GLOBAL__I 0x36AE20).
#include <iostream>

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x36AC90. The circle point is centre + rotated * radius with
//   rotated = (d.x * cos - d.y * sin, 0, d.z * cos + d.z * sin)
// as compiled: the y component stays at its zero initialisation and the x/z terms do not form a
// rotation about Y (shipped defect, kept). The trace runs on map `map` from `from` to that point
// (IAIPathfinding +0x88: arguments 1, -1, 0.0f, 0, null; the polygon out-value is discarded).
// [PLATFORM] retail keeps the products and sums in x87 extended precision.
bool TraceUtils::tracePointOnCircle(const Vec3& direction, const Vec3& centre, const Vec3& from, int map,
                                    float angle, float radius, Vec3& point)
{
    Vec3 target;
    target.x = 0.0f;
    target.y = 0.0f;
    target.z = 0.0f;
    const float sine =
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libSinfStored // ELF 0036ACCB
#else
std::sin
#endif
(angle);
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 0036ACD8..0036AD29: cosine, rotated components and radius products
    // stay live to the target's stores. The sine has already spilled above.
    const Real cosine = libCosf(angle); // ELF 0036ACD8
    const Real rotatedX = sub(mul(wide(direction.x), cosine), mul(wide(direction.y), wide(sine)));
    const Real rotatedZ = add(mul(wide(direction.z), cosine), mul(wide(direction.z), wide(sine)));
    target.x = store(add(mul(rotatedX, wide(radius)), wide(centre.x)));
    target.y = store(add(mul(wide(radius), wide(target.y)), wide(centre.y)));
    target.z = store(add(mul(rotatedZ, wide(radius)), wide(centre.z)));
#else
    const float cosine = std::cos(angle);
    const float rotatedX = direction.x * cosine - direction.y * sine;
    const float rotatedZ = direction.z * cosine + direction.z * sine;
    target.x = rotatedX * radius + centre.x;
    target.y = radius * target.y + centre.y;
    target.z = rotatedZ * radius + centre.z;
#endif
    unsigned int polygon;
    return IAIPathfinding::instance->trace(map, from, target, point, polygon, 1, -1, 0.0f, 0, 0);
}

} // namespace ai
} // namespace hfe
} // namespace dice
