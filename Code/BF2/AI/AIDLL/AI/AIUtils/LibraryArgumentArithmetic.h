// [INFERRED] Placement of the dedicated ELF expressions that compute maths-library
// arguments and the first operands combined with their results in bot code.
#pragma once
#include "../../../../Platform/X87Compat.h"
#include "../../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace library_argument_arithmetic {
using namespace bf2x87;
// ELF 002CFC61..002CFC7A / 002CFE66..002CFE75 / 002CFF17..002CFF26:
// no product or sum is stored before the dot is consumed.
inline Real dotYXZ(const Vec3& a, const Vec3& b)
{
    return add(add(mul(wide(a.y), wide(b.y)), mul(wide(a.x), wide(b.x))),
               mul(wide(a.z), wide(b.z)));
}
inline float clampedDotArgument(const Vec3& a, const Vec3& b)
{
    Real value = dotYXZ(a, b);
    if (quietGreater(wide(-1), value)) value = wide(-1);
    else if (quietGreater(value, wide(1))) value = wide(1);
    return store(value);
}
// ELF 002CF711..002CF753 / 002CF6B6..002CF6D0: only the completed argument stores.
inline float planePitchLogArgument(float pitch)
{
    return store(sub(wide(1), mul(wide(pitch), wide(18))));
}
inline float planeClimbLogArgument(float forward, float limit)
{
    return store(add(mul(sub(wide(forward), wide(limit)), wide(9)), wide(1)));
}
// ELF 001BD26D..001BD284 / 001BD35D..001BD374: the length test has no float store.
inline Real quadrantLengthSquared(const Vec2& direction)
{
    return add(mul(wide(direction.x), wide(direction.x)),
               mul(wide(direction.y), wide(direction.y)));
}
// ELF 001BD2B6..001BD2FD / 001BD3A6..001BD3ED: both products and the sum
// stay extended through the repeated ordered clamps. Unordered stays unordered.
inline float quadrantAcosArgument(const Vec2& direction, const Vec2& quadrant)
{
    Real value = add(mul(wide(direction.x), wide(quadrant.x)),
                     mul(wide(direction.y), wide(quadrant.y)));
    if (quietGreater(wide(-1), value)) value = wide(-1);
    else if (quietGreater(value, wide(1))) value = wide(1);
    return store(value);
}
// ELF 002E06A7..002E06B7 (AIMineManager::findSeedPolygonForATMine): the inlined
// nextFloat product (FILD qword of the draw, FMUL by the float 2^-32) is not
// stored; it is doubled and multiplied by the float pi, then stored as the
// SINF/COSF argument at 002E0725.
inline float mineProbeAngle(unsigned int draw)
{
    const Real unit = mul(wide(draw), wide(2.3283064e-10f));
    return store(mul(add(unit, unit), wide(3.14159274f)));
}
// ELF 002E070C..002E0732: radius minus two times the second unrounded draw
// product, plus two; stored once.
inline float mineProbeDistance(float radius, unsigned int draw)
{
    const Real unit = mul(wide(draw), wide(2.3283064e-10f));
    return store(add(mul(sub(wide(radius), wide(2.0f)), unit), wide(2.0f)));
}
// ELF 002C4D90..002C4E0D (EntryTankMoveToDirection::execute): the differences stay
// wide for the squared length, whose root and reciprocal are not stored; the
// stored components are scaled by the live reciprocal.
inline void tankDirection(float pointX, float pointY, float positionX, float positionY, float& x, float& y)
{
    const Real dx = sub(wide(pointX), wide(positionX));
    const Real dy = sub(wide(pointY), wide(positionY));
    x = store(dx);
    y = store(dy);
    const Real length = rootFloat(add(mul(dx, dx), mul(dy, dy)));
    if (quietGreater(length, wide(1e-06f))) {
        const Real inverse = div(wide(1.0f), length);
        x = store(mul(wide(x), inverse));
        y = store(mul(inverse, wide(y)));
    }
}
// ELF 002C4E10..002C4E44: the dot product is a wide sum; it is clamped to 1, an
// unordered or lower value becomes -1, and only the clamped value is stored as
// the ACOSF argument.
inline float tankAcosArgument(float x, float y, float normalX, float normalY)
{
    const Real dot = add(mul(wide(x), wide(normalX)), mul(wide(y), wide(normalY)));
    const Real upper = quietGreater(dot, wide(1.0f)) ? wide(1.0f) : dot;
    return store(quietGreater(upper, wide(-1.0f)) ? upper : wide(-1.0f));
}
} } } }
#endif
