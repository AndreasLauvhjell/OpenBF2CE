// [INFERRED] Placement of the dedicated ELF's zipline-entry expressions.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace zipline_entry_arithmetic {
using namespace bf2x87;
inline Real squaredDifference(const Vec3& a,const Vec3& b)
{
    const Real x=sub(wide(a.x),wide(b.x)), y=sub(wide(a.y),wide(b.y)), z=sub(wide(a.z),wide(b.z));
    return add(mul(z,z),add(mul(y,y),mul(x,x)));
}
// ELF 081D264D..081D283B: projection and closest-point differences never
// reload the incidental vector stores. The sentinel and unordered branches matter.
inline Real segmentDistance(const Vec3& start,const Vec3& end,const Vec3& from)
{
    const Real squared=squaredDifference(end,start);
    if (greater(wide(1.1920929e-7f),squared)) return wide(-1);
    const Real x=sub(wide(end.x),wide(start.x)), y=sub(wide(end.y),wide(start.y)), z=sub(wide(end.z),wide(start.z));
    const Real t=div(add(add(mul(sub(wide(from.x),wide(start.x)),x),
                              mul(sub(wide(from.y),wide(start.y)),y)),
                          mul(sub(wide(from.z),wide(start.z)),z)),squared);
    if (greater(wide(0),t) || greater(t,wide(1))) return wide(-1);
    const Real dx=sub(add(wide(start.x),mul(x,t)),wide(from.x));
    const Real dy=sub(add(wide(start.y),mul(y,t)),wide(from.y));
    const Real dz=sub(add(wide(start.z),mul(z,t)),wide(from.z));
    return add(mul(dz,dz),add(mul(dy,dy),mul(dx,dx)));
}
// ELF 081D22EB..081D2345: JBE accepts an unordered comparison.
inline bool longEnough(const Vec3& start,const Vec3& end,float minimum)
{ return !greater(mul(wide(minimum),wide(minimum)),squaredDifference(end,start)); }
} } } }
#endif
