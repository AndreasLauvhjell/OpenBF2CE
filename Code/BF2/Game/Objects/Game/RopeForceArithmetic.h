// [INFERRED] Placement for the dedicated ELF's rope impulse expressions.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rope_force_arithmetic {
using namespace bf2x87;
// ELF 08178308..08178346 / 08178428..08178466 / 08178528..08178566:
// impulse stays on the stack across particles; Y/Z products spill, X stays live.
inline void addImpulse(Vec3& force,const Vec3& direction,Real impulse)
{
    const Real x=mul(wide(direction.x),impulse);
    const float y=store(mul(wide(direction.y),impulse));
    const float z=store(mul(wide(direction.z),impulse));
    force={store(add(x,wide(force.x))),store(add(wide(y),wide(force.y))),store(add(wide(z),wide(force.z)))};
}
// ELF 081782A8..081782DD / 081783D4..081783F8.
inline float throwY(float y,float bias)
{ return store(add(wide(y),mul(bf2x87::abs(wide(y)),wide(bias)))); }
// ELF 081784D3..081784FC.
inline float dropY(float y,float bias)
{ return store(add(mul(wide(0.1f),wide(y)),wide(bias))); }
// ELF 08177F69..08177F7D: the quotient spills to length but its square uses ST0.
inline void segmentLength(float total,int count,float& length,float& squared)
{
    const Real value=div(wide(total),wide(static_cast<float>(count)));
    length=store(value); squared=store(mul(value,value));
}
// ELF 0817A96F..0817A98C: midpoint is stored by its callee; the height
// difference remains live for both range comparisons.
inline bool heightInRange(float midpoint,float height,float minimum,float maximum)
{
    const Real relative=sub(wide(midpoint),wide(height));
    return greaterEqual(relative,wide(minimum)) && greaterEqual(wide(maximum),relative);
}
} } } }
#endif
