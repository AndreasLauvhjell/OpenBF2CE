// [INFERRED] Shared placement for AI point-distance expressions.
#pragma once
#include "../../../../Platform/X87Compat.h"
#include "../../../../Math/Vec3.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace point_distance_arithmetic {
using namespace bf2x87;
// AI ELF 001EDC3C..001EDC9E, 001EDD2A..001EDD70 and 003A19B5..003A1A01:
// FST copies retain the differences; the sum is (dy*dy + dx*dx) + dz*dz.
inline Real squared(const Vec3& position,const Vec3& point)
{
    const Real dx=sub(wide(position.x),wide(point.x));
    const Real dy=sub(wide(position.y),wide(point.y));
    const Real dz=sub(wide(position.z),wide(point.z));
    store(dx); store(dy); store(dz);
    return add(add(mul(dy,dy),mul(dx,dx)),mul(dz,dz));
}
// AI ELF 003A1A03..003A1A26 / 003A1B45..003A1B4F: only the fallback
// narrows the root argument; the successful FSQRT and added margin stay live.
inline bool reachesEnd(const Vec3& end,const Vec3& from,float length)
{
    return greaterEqual(add(rootFloat(squared(end,from)),wide(0.05f)),wide(length));
}
} } } }
#endif
