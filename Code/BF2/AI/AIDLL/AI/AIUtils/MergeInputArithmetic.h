// [INFERRED] Grouping of the soldier-input merger's inline arithmetic.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace merge_input_arithmetic {
using namespace bf2x87;
// ELF 001D44D1..001D45D1: only the right axis's zero test reads a float copy.
inline void normalize(Vec2& axis,bool storedZero)
{
    const Real square=wide(axis.x)*wide(axis.x)+wide(axis.y)*wide(axis.y);
    if (wide(1.1920929e-7f)>bf2x87::abs(square-wide(1))) return;
    const Real zeroInput=storedZero ? wide(store(square)) : square;
    if (wide(1.4210855e-14f)>bf2x87::abs(zeroInput)) { axis={0,0};return; }
    const Real inverse=wide(1)/rootFloat(square); // ELF SQRTF fallbacks 001D4B39 / 001D4AE5
    const Real x=wide(axis.x)*inverse,y=inverse*wide(axis.y);
    axis={store(x),store(y)};
}
// ELF 001D4A0C..001D4AA0: each two-product row stores only after adding.
inline void rotate(Vec2& axis,float c,float s,float negativeSine,float secondCosine)
{
    const Real x=wide(c)*wide(axis.x)+wide(s)*wide(axis.y),
               y=wide(axis.x)*wide(negativeSine)+wide(axis.y)*wide(secondCosine);
    axis={store(x),store(y)};
}
// ELF 001D46A4..001D47E8: live dot, signed root, clamps and throttle product.
inline float control(const Vec2& axis,const Vec2& move,float throttle)
{
    const Real dot=wide(axis.x)*wide(move.x)+wide(axis.y)*wide(move.y);
    const float sign=dot>wide(0) ? 1 : wide(0)>dot ? -1 : 0;
    Real value=rootFloat(bf2x87::abs(dot))*wide(sign); // ELF SQRTF fallbacks 001D487B / 001D4841
    if (wide(-1)>value) value=wide(-1);
    else if (value>wide(1)) value=wide(1);
    return store(value*wide(std::fabs(throttle)));
}
// ELF 001D43ED..001D442D / 001D4119: zero Y lane and both differences stay live to the spill.
inline float focusDistance(const Vec3& position,const Vec3& focus)
{
    const Real x=wide(position.x)-wide(focus.x),z=wide(position.z)-wide(focus.z),y=wide(0)-wide(0);
    return store((x*x+y*y)+z*z);
}
}}}}
#endif
