// [INFERRED] Placement of the dedicated ELF collision-type argument computation.
#pragma once
#include "../../Math/Vec3.h"
#include "../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace collision_type_arithmetic {
using namespace bf2x87;
struct Arguments { float output, angle, incidence; };
// ELF 080DEF46..080DEFB0: the dot, square, root, hardness product and angle
// chain remain extended. The unordered root arm alone spills the incidence
// earlier, at 080DEFD6, across SQRTF.
inline Arguments arguments(const Vec3& speed, const Vec3& normal, float hardness)
{
    Real incidence = -add(add(mul(wide(normal.y), wide(speed.y)), mul(wide(normal.x), wide(speed.x))),
                          mul(wide(normal.z), wide(speed.z)));
    const Real square = sub(wide(1), mul(incidence, incidence));
    Real root = squareRoot(square);
    if (isNaN(root))
    {
        incidence = wide(store(incidence));
        root = wide(::sqrtf(store(square)));
    }
    const Real output = mul(root, wide(hardness));
    return {store(output), store(mul(sub(wide(1), output), wide(1.5707964f))), store(incidence)};
}
} } } }
#endif
