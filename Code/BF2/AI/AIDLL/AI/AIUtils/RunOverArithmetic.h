// [INFERRED] Grouping of the run-over action's inline interception arithmetic.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace run_over_arithmetic {
using namespace bf2x87;

// ELF 001DF709..001DF773: non-popping difference stores feed the live squared sum.
inline float distance(const Vec3& target,const Vec3& own)
{
    const Real x=wide(target.x)-wide(own.x),y=wide(target.y)-wide(own.y),
               z=wide(target.z)-wide(own.z);
    return store(rootFloat(z*z+(y*y+x*x))); // ELF SQRTF fallback 001DFADD
}

// ELF 001DF7A0..001DF864: predicted lanes and their differences remain live through FSQRT.
inline float refine(const Vec3& target,const Vec3& own,const Vec3& velocity,float time,float speed)
{
    const Real x=(wide(time)*wide(velocity.x)+wide(target.x))-wide(own.x),
               y=(wide(time)*wide(velocity.y)+wide(target.y))-wide(own.y),
               z=(wide(time)*wide(velocity.z)+wide(target.z))-wide(own.z);
    return store(rootFloat((y*y+x*x)+z*z)/wide(speed)); // ELF SQRTF fallback 001DFACE
}

// ELF 001DF872..001DF914: each multiply/add/subtract chain stores only its final difference.
inline Vec3 direction(const Vec3& target,const Vec3& own,const Vec3& velocity,float time)
{
    return {store((wide(time)*wide(velocity.x)+wide(target.x))-wide(own.x)),
            store((wide(time)*wide(velocity.y)+wide(target.y))-wide(own.y)),
            store((wide(time)*wide(velocity.z)+wide(target.z))-wide(own.z))};
}
}}}}
#endif
