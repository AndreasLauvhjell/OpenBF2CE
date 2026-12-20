// [INFERRED] Private helper placement for the recovered light-direction body.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace light_direction_arithmetic {

// Publishes the input before the near-unit/degenerate tests and normalizes in place.
inline void set(Vec3& output, const Vec3& input)
{
    using namespace bf2x87;
    const Real x=wide(input.x), y=wide(input.y), z=wide(input.z);
    output.x=store(x); const Real xx=mul(x,x);
    output.y=store(y); const Real yy=mul(y,y);
    output.z=store(z); const Real zz=mul(z,z);
    const Real squared=add(zz,add(yy,xx));
    const float difference=store(sub(squared,wide(1.0f)));
    if (!greater(wide(1.1920929e-07f),wide(std::fabs(difference))))
    {
        if (greater(wide(1.1920929e-07f),bf2x87::abs(squared)))
            output={0,0,0};
        else
        {
            const Real inverse=div(wide(1.0f),rootFloat(squared)); // ELF SQRTF 082B0AA4
            output.x=store(mul(wide(output.x),inverse));
            output.y=store(mul(wide(output.y),inverse));
            output.z=store(mul(inverse,wide(output.z)));
        }
    }
}
}}}}
#endif
