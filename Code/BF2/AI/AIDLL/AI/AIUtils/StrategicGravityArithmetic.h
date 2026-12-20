// [INFERRED] Grouping of strategic-area distance and gravity expressions.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace strategic_gravity_arithmetic {
using namespace bf2x87;
// ELF 0033AA16..0033AA4F: differences and root stay live until the float call argument.
inline float distance(const Vec2& position,const Vec2& centre)
{
    const Real x=wide(position.x)-wide(centre.x),z=wide(position.y)-wide(centre.y);
    return store(rootFloat(x*x+z*z)); // ELF SQRTF fallback 0033AA6B
}
// ELF 0033AA91..0033AABD: the division returns directly in ST0, with no float store.
inline Real gravity(float distance,float size)
{
    if (wide(1)>=wide(distance)) return wide(size);
    return wide(size)/(wide(distance)*wide(distance));
}
}}}}
#endif
