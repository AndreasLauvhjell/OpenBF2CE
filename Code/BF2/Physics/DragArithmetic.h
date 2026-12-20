// [INFERRED] Shared-header placement for the ELF drag arithmetic in the node translation units.
#pragma once
#include "../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate
#include "../Platform/X87Compat.h"
#include "../Math/Vec3.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace drag_arithmetic {
using namespace bf2x87;
struct Vector { Real x, y, z; };
inline Real squared(const Vector& v)
{ return add(add(mul(v.y,v.y),mul(v.x,v.x)),mul(v.z,v.z)); }
inline Real root(Real sq)
{
    return bf2x87::rootFloat(sq);
}
// ELF 0835F273/0835F30B/0835F3A8 and 08375CDB/08375D71/08375E0E.
// The rigid body's first axis compares a float copy; all other denominators compare live.
inline Vec3 project(const Vec3& v, const float* axis, bool storedTest)
{
    const Vector a{wide(axis[0]),wide(axis[1]),wide(axis[2])};
    const Real denominator = squared(a);
    const Real tested = storedTest ? wide(store(denominator)) : denominator;
    if (!lessEqual(bf2x87::abs(tested),wide(0.00000011920929f))) {
        const Real dot = add(add(mul(wide(v.y),a.y),mul(wide(v.x),a.x)),mul(wide(v.z),a.z));
        const Real k = div(dot,denominator);
        return {store(mul(a.x,k)),store(mul(a.y,k)),store(mul(a.z,k))};
    }
    return {0,0,0};
}
inline void accumulate(Vec3& sum, const Vec3& projection, Real scale)
{
    sum.x=store(add(mul(wide(projection.x),scale),wide(sum.x)));
    sum.y=store(add(mul(wide(projection.y),scale),wide(sum.y)));
    sum.z=store(add(mul(scale,wide(projection.z)),wide(sum.z)));
}
// ELF 0835F467/0835F9BB/08375ECD. Negative speeds take FCMOVBE; the other arm takes FCMOVNBE.
inline float clipped(float speed, Real drag)
{
    const Real s=wide(speed);
    const bool useDrag=less(s,wide(0)) ? !greater(s,drag) : greater(s,drag);
    return store(useDrag ? drag : s);
}
inline Vector lastStep(const Vec3& sum, const Vec3& projection, Real scale)
{
    const Real step=wide(tickrate::tickSeconds());   // [CHOSEN, not recovered] one tick, 1/30 s at 30 Hz
    return {mul(add(mul(wide(projection.x),scale),wide(sum.x)),step),
        wide(store(mul(add(mul(wide(projection.y),scale),wide(sum.y)),step))),
        wide(store(mul(add(mul(scale,wide(projection.z)),wide(sum.z)),step)))};
}
} } } }
#endif
