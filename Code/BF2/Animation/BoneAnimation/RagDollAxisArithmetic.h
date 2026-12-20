// [INFERRED] Private helper placement for the recovered ragdoll axis bodies.
#pragma once
#include "../../Platform/X87Compat.h"
#include "../../Math/Vec3.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace anim { namespace ragdoll_axis_arithmetic {

// Keeps the axis live for its norm, then scales the published float components.
inline hfe::Vec3 normalised(bf2x87::Real x, bf2x87::Real y, bf2x87::Real z)
{
    using namespace bf2x87;
    hfe::Vec3 result;
    result.x=store(x); const Real xx=mul(x,x);
    result.y=store(y); const Real yy=mul(y,y);
    result.z=store(z); const Real zz=mul(z,z);
    const Real squared=add(zz,add(yy,xx));
    const float difference=store(sub(squared,wide(1.0f)));
    const Real epsilon=wide(0x1p-23f);
    if (greater(epsilon,wide(std::fabs(difference)))) return result;
    if (greater(epsilon,bf2x87::abs(squared))) return {0,0,0};
    const Real inverse=div(wide(1),rootFloat(squared)); // ELF SQRTF 0834619F / 083462BF
    result.x=store(mul(wide(result.x),inverse));
    result.y=store(mul(wide(result.y),inverse));
    result.z=store(mul(inverse,wide(result.z)));
    return result;
}
}}}
#endif
