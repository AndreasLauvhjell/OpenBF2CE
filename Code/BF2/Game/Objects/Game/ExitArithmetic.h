// [INFERRED] Shared placement for the dedicated ELF exit and parachute expressions.
#pragma once
#include "../../../Physics/DragArithmetic.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace exit_arithmetic {
using namespace bf2x87;
// ELF 08195578..08195598: the height and clearance never spill; JBE includes unordered.
inline int parachuteTrigger(float y, Real height, float timer, float openHeight)
{
    const Real clearance=sub(wide(y),height);
    if (greater(wide(timer),wide(0))) return 4;
    return greater(wide(openHeight),clearance) ? 2 : 1;
}
// ELF 08198AAB..08198B56 / 08198EA0..08198EC5: differences stay live for length;
// only the near-one difference spills, and scaling reloads the stored vector.
inline Vec3 outward(const Vec3& exit,const Vec3& position)
{
    const drag_arithmetic::Vector v{sub(wide(exit.x),wide(position.x)),
        sub(wide(exit.y),wide(position.y)),sub(wide(exit.z),wide(position.z))};
    Vec3 result{store(v.x),store(v.y),store(v.z)};
    const Real squared=add(mul(v.z,v.z),add(mul(v.y,v.y),mul(v.x,v.x)));
    const Real epsilon=wide(0.00000011920929f);
    if (greater(epsilon,bf2x87::abs(wide(store(sub(squared,wide(1))))))) return result;
    if (greater(epsilon,bf2x87::abs(squared))) return {0,0,0};
    const Real inverse=div(wide(1),drag_arithmetic::root(squared));
    return {store(mul(wide(result.x),inverse)),store(mul(wide(result.y),inverse)),
        store(mul(inverse,wide(result.z)))};
}
// ELF 08198BF8..08198C2D: clearance spills before the virtual terrain query.
inline float clearance(float y) { return store(sub(wide(y),wide(0.5f))); }
// ELF 08198CDA..08198D5A: FSTS preserves each start lane for the endpoint addition.
inline void supportRay(const Vec3& exit,const Vec3& direction,Vec3& start,Vec3& end)
{
    const Real x=add(mul(wide(direction.x),wide(0.25f)),wide(exit.x));
    const Real y=add(mul(wide(direction.y),wide(0.25f)),wide(exit.y));
    const Real z=add(mul(wide(0.25f),wide(direction.z)),wide(exit.z));
    start={store(x),store(y),store(z)};
    end={store(add(x,wide(0))),store(add(y,wide(-5))),store(add(z,wide(0)))};
}
// ELF 08198F1E..08198F96: all affine sums remain extended until the final stores.
inline Vec3 transformed(const float* m,const Vec3& p)
{
    return {store(add(add(add(mul(wide(m[4]),wide(p.y)),mul(wide(m[0]),wide(p.x))),
        mul(wide(m[8]),wide(p.z))),wide(m[12]))),
        store(add(add(mul(wide(m[9]),wide(p.z)),add(mul(wide(m[5]),wide(p.y)),
        mul(wide(m[1]),wide(p.x)))),wide(m[13]))),
        store(add(add(mul(wide(p.z),wide(m[10])),add(mul(wide(p.y),wide(m[6])),
        mul(wide(p.x),wide(m[2])))),wide(m[14])))};
}
} } } }
#endif
