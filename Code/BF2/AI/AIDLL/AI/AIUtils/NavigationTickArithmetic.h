// [INFERRED] Grouping of navigation update expressions.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "NavigationArithmetic.h"
namespace dice { namespace hfe { namespace ai { namespace navigation_tick_arithmetic {
using namespace bf2x87;

// ELF 0019415F..00194171: JBE recomputes on equality and unordered elapsed time.
inline bool cachedHeading(double now,double previous)
{ return wide(.5)>wide(now)-wide(previous); }

// ELF 001944B2..001945C7: live unit test, float zero-test copy, live reciprocal.
inline void normalHeading(Vec2& direction)
{
    const Real sum=wide(direction.y)*wide(direction.y)+wide(direction.x)*wide(direction.x);
    if (wide(1.1920928955078125e-7f)>bf2x87::abs(sum-wide(1))) return;
    if (1.4210854715202004e-14f>std::fabs(store(sum))) {
        direction={0,0};return;
    }
    const Real inverse=wide(1)/rootFloat(sum); // ELF SQRTF fallback 001945D4
    direction.x=store(wide(direction.x)*inverse);
    direction.y=store(inverse*wide(direction.y));
}

// ELF 00194DA3..00194DF6: distance spills before the radius callback.
inline float obstacleSquare(const Vec3& position,const Vec3& point)
{
    const Real x=wide(point.x)-wide(position.x),y=wide(point.y)-wide(position.y),
               z=wide(point.z)-wide(position.z);
    return store(z*z+(y*y+x*x));
}

// ELF 00195064..001950E3: X/Y differences compare live; Z compares its float copy.
// JB on X/Y and the inverted JAE on Z refresh the cache on unordered input.
inline bool traceMoved(const Vec3& position,const Vec3& previous)
{
    const Real epsilon=wide(1.1920928955078125e-7f);
    if (!(epsilon>=bf2x87::abs(wide(position.x)-wide(previous.x)))) return true;
    if (!(epsilon>=bf2x87::abs(wide(position.y)-wide(previous.y)))) return true;
    return !(1.1920928955078125e-7f>=std::fabs(store(wide(position.z)-wide(previous.z))));
}
}}}}
#endif
