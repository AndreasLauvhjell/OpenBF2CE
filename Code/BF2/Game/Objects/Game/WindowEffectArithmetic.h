// [INFERRED] Private placement of dedicated broken-window expressions.
#pragma once
#include "../../../Physics/ResponseArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace window_effect_arithmetic {
using namespace response_arithmetic;
// ELF 08174674..0817479C: both edge differences remain live through the cross
// product and its norm; the normal lanes and signed unit difference have float copies.
inline Vec3 normal(const Vec3& a,const Vec3& b,const Vec3& c)
{
    const Vector ab=minus(load(b),load(a));stored(ab);
    const Vector ac=minus(load(c),load(a));stored(ac);
    const Real x=sub(mul(ab.y,ac.z),mul(ab.z,ac.y));
    const Real y=sub(mul(ab.z,ac.x),mul(ac.z,ab.x));
    const Real z=sub(mul(ab.x,ac.y),mul(ab.y,ac.x));
    Vec3 value{store(x),store(y),store(z)};
    const Real square=add(mul(z,z),add(mul(y,y),mul(x,x)));
    if(quietGreater(wide(FLT_EPSILON),bf2x87::abs(wide(store(sub(square,wide(1)))))))return value;
    if(quietGreater(wide(FLT_EPSILON),bf2x87::abs(square)))return {0,0,0};
    return stored(times(load(value),div(wide(1),rootFloat(square)))); // ELF SQRTF 08174A49
}
// ELF 08174804..0817489F: each lane has its own operand association.
inline Vec3 centre(const Mat4& m,const Vec3& c)
{
    const Real x=add(add(add(mul(wide(m.m[4]),wide(c.y)),mul(wide(m.m[0]),wide(c.x))),mul(wide(m.m[8]),wide(c.z))),wide(m.m[12]));
    const Real y=add(add(mul(wide(m.m[9]),wide(c.z)),add(mul(wide(m.m[5]),wide(c.y)),mul(wide(m.m[1]),wide(c.x)))),wide(m.m[13]));
    const Real z=add(add(mul(wide(c.z),wide(m.m[10])),add(mul(wide(c.y),wide(m.m[6])),mul(wide(c.x),wide(m.m[2])))),wide(m.m[14]));
    return {store(x),store(y),store(z)};
}
// ELF 081748E4..08174976: only these three lanes pass through FLDS/FSTPS.
inline Mat4 effectCopy(const Mat4& source)
{
    Mat4 result=source;result.m[6]=store(wideQuiet(source.m[6]));result.m[10]=store(wideQuiet(source.m[10]));
    result.m[14]=store(wideQuiet(source.m[14]));return result;
}
// ELF 08175D85..08175DBD: descending strict tests; unordered keeps index zero.
inline int effectIndex(float width,Real height,const Vec3& sizes)
{
    int horizontal=0,vertical=0;
    const float limits[]={sizes.x,sizes.y,sizes.z};
    for(int i=2;i>=0;--i)if(quietGreater(wide(width),wide(limits[i]))){horizontal=i;break;}
    for(int i=2;i>=0;--i)if(quietGreater(height,wide(limits[i]))){vertical=i;break;}
    return horizontal*3+vertical;
}
}}}}
#endif
