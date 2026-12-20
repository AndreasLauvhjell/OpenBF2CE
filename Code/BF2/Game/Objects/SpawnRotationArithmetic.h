// [INFERRED] Placement of the dedicated ELF spawn-facing arithmetic.
#pragma once
#include "../../Math/Vec3.h"
#include "../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace spawn_rotation_arithmetic {
using namespace bf2x87;
// ELF 08115501..08115671: marker sums and differences stay live through the
// first length. Normalization reloads the float components, keeps its reciprocal
// extended and stores each product separately. Unordered tests take the root.
inline Vec3 direction(const Vec3& position, const Vec3& offset, const Vec3& last, bool& near)
{
    const Real x = sub(add(wide(offset.x), wide(position.x)), wide(last.x));
    const Real y = sub(add(wide(offset.y), wide(position.y)), wide(last.y));
    const Real z = sub(add(wide(offset.z), wide(position.z)), wide(last.z));
    Vec3 result{store(x), store(y), store(z)};
    near = quietGreater(wide(1), rootFloat(add(add(mul(y, y), mul(x, x)), mul(z, z))));
    if (near)
        return result;
    const Real rx = wide(result.x), ry = wide(result.y), rz = wide(result.z);
    const Real squared = add(add(mul(ry, ry), mul(rx, rx)), mul(rz, rz));
    const Real epsilon = wide(1.192092896e-07f);
    if (!quietGreater(epsilon, bf2x87::abs(wide(store(sub(squared, wide(1)))))))
    {
        if (!quietGreater(epsilon, bf2x87::abs(squared)))
        {
            const Real inverse = div(wide(1), rootFloat(squared));
            result.x = store(mul(rx, inverse));
            result.y = store(mul(ry, inverse));
            result.z = store(mul(inverse, rz));
        }
        else
            result.x = result.y = result.z = 0.0f;
    }
    return result;
}
} } }
#endif
