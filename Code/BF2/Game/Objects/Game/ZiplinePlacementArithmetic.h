// [INFERRED] Shared placement for dedicated zipline placement expressions.
#pragma once
#include "TraversalArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace zipline_placement_arithmetic {
using namespace bf2x87;
// ELF 081D1F16..081D1FD4: first endpoints spill before their difference.
inline void firstRay(const Vec3& p,const float* m,float offset,Vec3& from,Vec3& direction)
{
    const Real x=add(mul(wide(m[8]),wide(offset)),wide(p.x));
    const Real y=add(mul(wide(m[9]),wide(offset)),wide(p.y));
    const Real z=add(mul(wide(offset),wide(m[10])),wide(p.z));
    from={store(x),store(sub(y,wide(1))),store(z)};
    const Vec3 to{store(x),store(add(wide(1),y)),store(z)};
    direction={store(sub(wide(to.x),wide(from.x))),store(sub(wide(to.y),wide(from.y))),store(sub(wide(to.z),wide(from.z)))};
}
// ELF 081D2043..081D208E: second endpoints stay live for subtraction.
inline void secondRay(const Vec3& p,Vec3& from,Vec3& direction)
{
    const Real low=sub(wide(p.y),wide(1)),high=add(wide(1),wide(p.y));
    from={p.x,store(low),p.z}; store(high);
    direction={store(sub(wide(p.x),wide(p.x))),store(sub(high,low)),store(sub(wide(p.z),wide(p.z)))};
}
} } } }
#endif
