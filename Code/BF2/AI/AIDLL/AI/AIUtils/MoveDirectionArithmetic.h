// Selective stores in the dedicated obstacle-direction calculation.
#ifndef BF2_AI_MOVEDIRECTIONARITHMETIC_H
#define BF2_AI_MOVEDIRECTIONARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace move_direction_arithmetic {
using bf2x87::wide;
using R = bf2x87::Real;

// ELF 001D5E8C..001D5EC5: Y spills before the absolute sum; JB includes unordered.
inline bool needsSprintFocus(const Vec2& target)
{
    const R x = bf2x87::abs(wide(target.x)-wide(0));
    const float y = bf2x87::store(wide(target.y)-wide(0));
    return !(wide(1.1920929e-07f) >= x+bf2x87::abs(wide(y)));
}

// Publish component differences while retaining their live values for the squared length.
inline R difference(Vec2& output, const Vec2& a, const Vec2& b)
{
    const R x=wide(a.x)-wide(b.x), y=wide(a.y)-wide(b.y);
    output.x=bf2x87::store(x);
    output.y=bf2x87::store(y);
    return y*y+x*x;
}

// Normalize live component differences, selecting the caller's stored or live zero test.
// The near-unit test and square root always consume the live squared length.
inline void normalize(Vec2& output, R x, R y, bool storedZero)
{
    output.x=bf2x87::store(x);
    output.y=bf2x87::store(y);
    const R sum=y*y+x*x;
    if (wide(1.1920929e-07f)>bf2x87::abs(sum-wide(1))) return;
    const R zeroTest=storedZero ? wide(bf2x87::store(sum)) : sum;
    if (wide(1.4210855e-14f)>bf2x87::abs(zeroTest)) {
        output.x=output.y=0;
        return;
    }
    const R inverse=wide(1)/bf2x87::rootFloat(sum);
    output.x=bf2x87::store(wide(output.x)*inverse);
    output.y=bf2x87::store(inverse*wide(output.y));
}

// Scale both stored components by one live reciprocal of the stored distance.
inline void scale(Vec2& output, float distance)
{
    const R inverse=wide(1)/wide(distance);
    output.x=bf2x87::store(wide(output.x)*inverse);
    output.y=bf2x87::store(inverse*wide(output.y));
}

// The avoidance-dot branch takes the straight path on unordered comparisons too.
inline bool straight(const Vec2& avoid, const Vec2& obstacle)
{
    return !(wide(.05f)>wide(avoid.y)*wide(obstacle.y)+wide(avoid.x)*wide(obstacle.x));
}
}}}}
#endif
#endif
