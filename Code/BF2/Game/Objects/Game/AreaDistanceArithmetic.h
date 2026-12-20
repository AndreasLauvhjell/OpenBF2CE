// [INFERRED] Private helper placement for the recovered area and supply bodies.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace area_distance_arithmetic {

// Computes to-from with live differences and a live root; scratch copies do not feed the norm.
inline bf2x87::Real distance(const Vec3& from,const Vec3& to)
{
    using namespace bf2x87;
    const Real x=sub(wide(to.x),wide(from.x)), y=sub(wide(to.y),wide(from.y));
    const Real z=sub(wide(to.z),wide(from.z));
    (void)store(x);const Real xx=mul(x,x);
    (void)store(y);const Real yy=mul(y,y);
    (void)store(z);const Real zz=mul(z,z);
    return rootFloat(add(zz,add(yy,xx))); // ELF SQRTF 081BA419 / 081BA654 / 081BEE68 / 081C54D5 / 081C5610 / 081C569B / 08202DBB
}

// Returns a normalized direction using live differences and copied output lanes.
inline Vec3 direction(const Vec3& from,const Vec3& to)
{
    using namespace bf2x87;
    const Real x=sub(wide(to.x),wide(from.x)),y=sub(wide(to.y),wide(from.y));
    const Real z=sub(wide(to.z),wide(from.z));
    Vec3 result;
    result.x=store(x);const Real xx=mul(x,x);
    result.y=store(y);const Real yy=mul(y,y);
    result.z=store(z);const Real zz=mul(z,z);
    const Real squared=add(zz,add(yy,xx));
    const float signedDifference=store(sub(squared,wide(1))); // ELF 081BE564, before FABS
    if (!less(bf2x87::abs(wide(signedDifference)),wide(0x1p-23f)))
    {
        if (less(bf2x87::abs(squared),wide(0x1p-23f))) result=Vec3{0,0,0};
        else
        {
            const Real scale=div(wide(1),rootFloat(squared)); // ELF SQRTF 081BE6DB
            result.x=store(mul(wide(result.x),scale));
            result.y=store(mul(wide(result.y),scale));
            result.z=store(mul(wide(result.z),scale));
        }
    }
    return result;
}
}}}}
#endif
