// [INFERRED] Shared placement for dedicated object movement expressions.
#pragma once
#include "../../../Physics/DragArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace object_motion_arithmetic {
using namespace drag_arithmetic;
inline Real squaredDifference(const Vec3& a,const Vec3& b)
{
    const Vector d{sub(wide(a.x),wide(b.x)),sub(wide(a.y),wide(b.y)),sub(wide(a.z),wide(b.z))};
    store(d.x); store(d.y); store(d.z);
    return add(add(mul(d.x,d.x),mul(d.y,d.y)),mul(d.z,d.z));
}
// ELF 08176C79..08176CD2: saved differences do not round the squared norm.
inline bool stationary(const Vec3& previous,const Vec3& current)
{
    return greater(wide(0.01f),squaredDifference(current,previous));
}
} } } }
#endif
