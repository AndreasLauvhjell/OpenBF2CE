// [INFERRED] Placement of dedicated ELF expressions surrounding library calls.
#pragma once
#include "../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate
#include "TraversalArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace library_site_arithmetic {
using namespace bf2x87;
// FUCOMI ordered predicates: a quiet NaN changes flags without raising invalid.
inline bool quietLessEqual(Real a,Real b)
{ return !isNaN(a)&&!isNaN(b)&&a<=b; }
inline bool quietGreaterEqual(Real a,Real b)
{ return !isNaN(a)&&!isNaN(b)&&a>=b; }
inline Real clamp(Real x,Real low,Real high)
{ return quietGreater(low,x)?low:(quietGreater(x,high)?high:x); }
// ELF 0817AE2B..0817AEC7 / 0817B369..0817B3F3.
inline Vec3 ropeHorizontal(Vec3 v)
{
    v.y=0;
    const Real x=wide(v.x),y=wide(v.y),z=wide(v.z);
    const Real sq=add(add(mul(x,x),mul(y,y)),mul(z,z));
    const Real epsilon=wide(0.00000011920929f);
    if(quietGreater(epsilon,bf2x87::abs(wide(store(sub(sq,wide(1)))))))return v;
    if(quietGreater(epsilon,bf2x87::abs(sq)))return {0,0,0};
    const Real inverse=div(wide(1),traversal_arithmetic::root(sq));
    return {store(mul(x,inverse)),store(mul(y,inverse)),store(mul(inverse,z))};
}
// ELF 0817AEC2..0817AF0E / 0817B3EE..0817B40E: no angle spill before correction.
inline Real ropeYaw(const Vec3& v)
{
    const float argument=store(clamp(wide(v.x),wide(-1),wide(1)));
    Real angle=mul(libAsinf(argument),wide(57.295776f)); // ELF calls 0817AEC2 / 0817B3EE
    return quietGreater(wide(0),wide(v.z))?sub(wide(180),angle):angle;
}
inline Real entryScore(Real yaw,float facing,float distance)
{
    if(quietGreater(wide(0),yaw))yaw=add(yaw,wide(360));
    return add(div(bf2x87::abs(sub(yaw,wide(facing))),wide(100)),wide(distance));
}
struct EntryDistance { Vec3 delta;float distance;Real storedSquare; };
// ELF 0817AB5D..0817ABFD: root uses live differences; radius test reloads their stores.
inline EntryDistance entryDistance(const Vec3& midpoint,const Vec3& position)
{
    const Real x=sub(wide(midpoint.x),wide(position.x));
    const Real y=sub(wide(midpoint.y),wide(position.y));
    const Real z=sub(wide(midpoint.z),wide(position.z));
    const Vec3 delta{store(x),store(y),store(z)};
    const Real live=add(add(mul(y,y),mul(x,x)),mul(z,z));
    const Real dx=wide(delta.x),dy=wide(delta.y),dz=wide(delta.z);
    float distance=store(squareRoot(live)); // ELF 0817AB97: store before the unordered test.
    if(isNaN(wide(distance)))distance=std::sqrt(store(live)); // ELF SQRTF 0817B103
    return {delta,distance,add(add(mul(dx,dx),mul(dy,dy)),mul(dz,dz))};
}
// ELF 081CD4F2..081CD529: clamp the live quotient, including unordered passthrough.
inline float uavArgument(float speed,float radius)
{ return store(clamp(div(wide(speed),mul(wide(radius),wide(tickrate::ticksPerSecondF()))),wide(-1),wide(1))); }
inline Real uavRadius(float radius,float& saved)
{ const Real value=add(wide(5),wide(radius));saved=store(value);return value; }
// ELF 081CD5A3..081CD5AD / 081CD647..081CD657: compare live, select old on unordered, then store.
inline float uavHeight(float maximum,Real candidate)
{ return store(quietGreater(candidate,wide(maximum))?candidate:wide(maximum)); }
// ELF 081CD5F0..081CD633. The integer's SSE conversion is supplied by the caller.
inline Vec3 uavSample(const Vec3& p,float radius,float square,float resolution,float index,float xs,float zs)
{
    const Real i=wide(index);
    const Real x=add(mul(traversal_arithmetic::root(add(wide(square),i)),wide(xs)),wide(p.x));
    const Real z=add(mul(mul(div(i,wide(resolution)),wide(radius)),wide(zs)),wide(p.z));
    return {store(x),p.y,store(z)};
}
} } } }
#endif
