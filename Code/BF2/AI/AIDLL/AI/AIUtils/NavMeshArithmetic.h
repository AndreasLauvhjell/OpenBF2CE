// [INFERRED] Grouping of inline navigation-mesh bounds and half-plane expressions.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Math/DoubleVec3.h"
#include "../../../../Platform/X87Compat.h"
#include <cstdint>
namespace dice { namespace hfe { namespace ai { namespace nav_mesh_arithmetic {
using namespace bf2x87;

// ELF 003127F1..00312824: the upper-bound additions are live at each ordered comparison.
inline bool vertexInside(const Vec2& minimum,float size,const Vec3& vertex)
{
    return wide(vertex.x)>=wide(minimum.x) && wide(minimum.x)+wide(size)>=wide(vertex.x)
        && wide(vertex.z)>=wide(minimum.y) && wide(minimum.y)+wide(size)>=wide(vertex.z);
}

// ELF 0031259A..00312650: differences, cross products and dot products stay live.
inline bool cornerInside(const Vec3& a,const Vec3& b,const Vec3& corner,const Vec3& normal)
{
    const Real dx=wide(b.x)-wide(a.x),dz=wide(b.z)-wide(a.z),
               ox=wide(corner.x)-wide(a.x),oz=wide(corner.z)-wide(a.z);
    const Real x=wide(0)*dz-wide(0)*oz,y=oz*dx-dz*ox,z=ox*wide(0)-dx*wide(0);
    return wide(0)>z*wide(normal.z)+(y*wide(normal.y)+x*wide(normal.x));
}

// ELF 00312BBB..00312BF6: signed integer-to-float conversions precede the live division.
inline Real splitRatio(int count,int a,int b,int c,int d)
{
    const std::uint32_t bits=static_cast<std::uint32_t>(a)+static_cast<std::uint32_t>(b)
        +static_cast<std::uint32_t>(c)+static_cast<std::uint32_t>(d);
    const float numerator=static_cast<float>(count),denominator=static_cast<float>(static_cast<std::int32_t>(bits));
    return wide(numerator)/wide(denominator);
}

// ELF 003021DC..003021F8 / 0030329A..003032C2: select before the sole extent store.
template<class Scalar> inline Real extent(Scalar minX,Scalar minZ,Scalar maxX,Scalar maxZ)
{
    const Real x=wide(maxX)-wide(minX),z=wide(maxZ)-wide(minZ);
    return z>x ? z : x;
}

// ELF 0030256D..003025D1 / 0030387E..003038E7: live unit test, stored float zero test.
inline void normalFloat(Vec3& normal)
{
    const Real sum=(wide(normal.y)*wide(normal.y)+wide(normal.x)*wide(normal.x))
        +wide(normal.z)*wide(normal.z);
    if (wide(1.1920928955078125e-7f)>bf2x87::abs(sum-wide(1))) return;
    if (1.1920928955078125e-7f>std::fabs(store(sum))) {
        normal.x=normal.y=normal.z=0;return;
    }
    const Real inverse=wide(1)/rootFloat(sum); // ELF SQRTF fallbacks 00302B88 / 003039E8
    const Real y=wide(normal.y)*inverse,z=wide(normal.z)*inverse,x=wide(normal.x)*inverse;
    normal.y=store(y);normal.z=store(z);normal.x=store(x);
}

// ELF 003037CF..00303809 / 00303A02..00303A28: both tests and the reciprocal stay live.
inline void normalDouble(DoubleVec3& normal)
{
    const Real sum=(wide(normal.x)*wide(normal.x)+wide(normal.y)*wide(normal.y))
        +wide(normal.z)*wide(normal.z);
    if (wide(1.1920928955078125e-7f)>bf2x87::abs(sum-wide(1))) return;
    if (wide(1.1920928955078125e-7f)>bf2x87::abs(sum)) {
        normal.x=normal.y=normal.z=0;return;
    }
    const Real inverse=wide(1)/rootDouble(sum); // ELF SQRT fallback 00303A38
    const Real y=wide(normal.y)*inverse,z=wide(normal.z)*inverse,x=wide(normal.x)*inverse;
    normal.y=storeDouble(y);normal.z=storeDouble(z);normal.x=storeDouble(x);
}
}}}}
#endif
