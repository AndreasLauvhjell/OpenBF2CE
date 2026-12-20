// [INFERRED] Grouping of the dedicated path-search expressions.
#pragma once
#include "SquadTickArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace path_cost_arithmetic {
using namespace bf2x87;
// ELF 0030008E..003000E9 / 0032109F..003210FA: scratch stores do not pop.
inline Real heuristic(float cost,const Vec3& goal,const Vec3& entry)
{ return rootFloat(squad_tick_arithmetic::square(goal,entry))+wide(cost); }
// ELF 00300518..00300546: add, halve, then store each component.
inline float midpoint(float a,float b)
{ return store((wide(a)+wide(b))*wide(.5f)); }
// ELF 002FFFAA..00300034: the normal dot stores before the third normal lookup;
// each penalty stays live until its final cost/extra store.
inline float normalDot(const Vec3& a,const Vec3& b)
{ return store((wide(a.x)*wide(b.x)+wide(a.y)*wide(b.y))+wide(a.z)*wide(b.z)); }
inline void penalties(float upright,float turn,float& cost,float& extra)
{
    Real slope=wide(upright)*wide(5)-wide(4),bend=wide(turn)*wide(5)-wide(4);
    if (!(slope>wide(0))) slope=wide(0);
    if (!(bend>wide(0))) bend=wide(0);
    const Real slopeFactor=wide(4)-slope*slope*wide(3),bendTerm=wide(2)-bend*bend;
    extra=store(bendTerm*bendTerm);cost=store(slopeFactor*slopeFactor*wide(cost));
}
// ELF 00315017..0031503C: live distance, strict comparison; NaN has no match.
inline bool matchingPortal(const Vec3& a,const Vec3& b)
{ return wide(.01f)>squad_tick_arithmetic::square(a,b); }
}}}}
#endif
