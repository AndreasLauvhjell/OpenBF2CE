// [INFERRED] Private placement of dedicated zipline endpoint expressions.
#pragma once
#include "TraversalArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace zipline_endpoint_arithmetic {
using namespace bf2x87;
// ELF 081D1A4C..081D1B09: retain differences through the norm, then
// reload their float stores for normalization and the search-radius products.
inline Vec3 direction(const Vec3& start,const Vec3& target,const float& radius)
{
    const Real x=sub(wide(target.x),wide(start.x)),y=sub(wide(target.y),wide(start.y)),z=sub(wide(target.z),wide(start.z));
    Vec3 value{store(x),store(y),store(z)};
    const Real square=add(mul(z,z),add(mul(y,y),mul(x,x)));
    if(!quietGreater(wide(FLT_EPSILON),bf2x87::abs(wide(store(sub(square,wide(1)))))))
    {
        if(quietGreater(wide(FLT_EPSILON),bf2x87::abs(square)))value={0,0,0};
        else
        {
            const Real root=rootFloat(square); // ELF SQRTF 081D1ED5
            const Real inverse=div(wide(1),root);
            value={store(mul(wide(value.x),inverse)),store(mul(wide(value.y),inverse)),store(mul(inverse,wide(value.z)))};
        }
    }
    const Real scale=wide(radius);
    return {store(mul(scale,wide(value.x))),store(mul(scale,wide(value.y))),store(mul(scale,wide(value.z)))};
}
// ELF 081D1C7C..081D1CB7: the endpoint reloads the start after query callbacks.
inline Vec3 endpoint(const Vec3& start,const Vec3& direction)
{
    return {store(add(wide(direction.x),wide(start.x))),store(add(wide(direction.y),wide(start.y))),store(add(wide(direction.z),wide(start.z)))};
}
}}}}
#endif
