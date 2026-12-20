// [INFERRED] Private helper placement for the dedicated effect-motion bodies.
#pragma once
#include "../../../Math/Mat4.h"
#include "../../../Platform/X87Compat.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace effect_motion_arithmetic {
using namespace bf2x87;
inline float load(float value)
{
#if defined(BF2X87_SOFT_EXTENDED)
    return store(wideQuiet(value));
#else
    volatile Real loaded=wideQuiet(value);
    return store(loaded);
#endif
}
inline float magnitude(const Vec3& speed)
{
    const Real x=wide(speed.x),y=wide(speed.y),z=wide(speed.z);
    const Real squared=add(add(mul(y,y),mul(x,x)),mul(z,z));
    const Real first=rootFloat(squared); // ELF SQRTF 081FA2A9
    const Real second=squareRoot(first);
    const float copy=store(second); // 081FA183: the copy precedes the unordered branch
    return isNaN(second) ? store(wide(::sqrtf(store(first)))) : copy; // ELF SQRTF 081FA294
}
inline Real length(const Vec3& value)
{
    const Real x=wide(value.x),y=wide(value.y),z=wide(value.z);
    return rootFloat(add(add(mul(y,y),mul(x,x)),mul(z,z))); // ELF SQRTF 081FB910 / 081FB84A / 081FB83B / 081FB82C
}
inline Real clampUnit(Real value)
{
    if (less(value,wide(0))) return wide(0);
    if (greater(value,wide(1))) return wide(1);
    return value;
}
inline Real property(const Vec2& range,const float (&factors)[6])
{
    const int order[]={0,3,4,2,1,5};
    Real result=sub(wide(range.y),wide(range.x));
    for(int i:order)result=mul(result,wide(factors[i]));
    return add(result,wide(range.x)); // ELF 081FB744..081FB776, no intermediate store
}
inline void normalize(Vec3& speed)
{
    const Real x=wide(speed.x),y=wide(speed.y),z=wide(speed.z);
    const Real squared=add(add(mul(y,y),mul(x,x)),mul(z,z));
    const float difference=store(sub(squared,wide(1))); // ELF 081FA1C5
    if (less(bf2x87::abs(wide(difference)),wide(0x1p-23f))) return;
    if (less(bf2x87::abs(squared),wide(0x1p-23f))) {speed=Vec3{0,0,0};return;}
    const Real inverse=div(wide(1),rootFloat(squared)); // ELF SQRTF 081FA281
    speed.x=store(mul(wide(speed.x),inverse));
    speed.y=store(mul(wide(speed.y),inverse));
    speed.z=store(mul(inverse,wide(speed.z)));
}
inline Vec3 downDirection(const Mat4& matrix,float distance)
{
    const Real x=wide(0),y=wide(-1),z=wide(0),scale=wide(distance);
    // 08202B1D..08202B96 retains every product and sum until each scaled lane store.
    const Real a=add(add(mul(wide(matrix.m[4]),y),mul(wide(matrix.m[0]),x)),mul(wide(matrix.m[8]),z));
    const Real b=add(mul(wide(matrix.m[9]),z),add(mul(wide(matrix.m[5]),y),mul(wide(matrix.m[1]),x)));
    const Real c=add(mul(z,wide(matrix.m[10])),add(mul(y,wide(matrix.m[6])),mul(x,wide(matrix.m[2]))));
    return Vec3{store(mul(a,scale)),store(mul(b,scale)),store(mul(c,scale))};
}
}}}}
#endif
