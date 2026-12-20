// [INFERRED] Grouping of the bridge reset's inline x87 expressions.
#pragma once
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace bridge_arithmetic {
using namespace bf2x87;

// ELF 00349B78..00349BC7: the squared bound spills before the first neighbouring handle call.
inline float bound(Real radius)
{ const Real diameter=radius+radius+wide(5);return store(diameter*diameter); }

// ELF 00349C14..00349C93: copies store without replacing the live differences.
inline Real difference(const Vec3& neighbour,const Vec3& position,Vec3& result)
{
    const Real x=wide(neighbour.x)-wide(position.x),y=wide(neighbour.y)-wide(position.y),
               z=wide(neighbour.z)-wide(position.z);
    result={store(x),store(y),store(z)};
    return (x*x+y*y)+z*z;
}

// ELF 00349D22..00349DD0: the unit test is live; the zero test reads a float copy.
inline void normalize(Vec3& value,Real square)
{
    if (wide(1.1920928955078125e-7f)>bf2x87::abs(square-wide(1))) return;
    if (1.1920928955078125e-7f>std::fabs(store(square))) { value={0,0,0};return; }
    const Real inverse=wide(1)/rootFloat(square); // ELF SQRTF fallback 00349DDA
    value.x=store(wide(value.x)*inverse);
    const Real y=wide(value.y)*inverse,z=inverse*wide(value.z);
    value.y=store(y);value.z=store(z);
}
}}}}
#endif
