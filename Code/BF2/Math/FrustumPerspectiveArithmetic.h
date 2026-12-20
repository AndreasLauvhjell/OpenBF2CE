// [INFERRED] Private helper placement for the recovered perspective-frustum body.
#pragma once
#include "Frustum.h"
#include "../Platform/X87Compat.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace frustum_perspective_arithmetic {
using namespace bf2x87;

// Retains the load's quieting effect even for components copied without arithmetic.
inline float load(float value)
{
#if defined(BF2X87_SOFT_EXTENDED)
    return store(wideQuiet(value));
#else
    volatile Real loaded=wideQuiet(value);
    return store(loaded);
#endif
}

// Side-plane normalization tests the live norm and near-unit difference.
inline void normalize(Vec3& value)
{
    const Real x=wide(value.x),y=wide(value.y),z=wide(value.z);
    const Real squared=add(mul(z,z),add(mul(y,y),mul(x,x)));
    if (less(bf2x87::abs(sub(squared,wide(1))),wide(0x1p-23f))) return;
    if (less(bf2x87::abs(squared),wide(0x1p-23f))) {value=Vec3{0,0,0};return;}
    const Real inverse=div(wide(1),rootFloat(squared)); // ELF SQRTF 083B14CF / 083B145B / 083B13F2 / 083B1396 / 004949F2 / 00494976 / 00494905 / 004948A1
    value.x=store(mul(x,inverse));value.y=store(mul(y,inverse));value.z=store(mul(z,inverse));
}

// Copies four rows in the original order, including each row's first FLD/FSTPS.
inline void copy(Mat4& destination,const Mat4& source)
{
    for(unsigned row=0;row<16;row+=4)
    {
        const float a=load(source.m[row]),b=source.m[row+1],c=source.m[row+2],d=source.m[row+3];
        destination.m[row]=a;destination.m[row+1]=b;destination.m[row+2]=c;destination.m[row+3]=d;
    }
}

// Builds the provisional midpoint, then transforms its stored coordinates.
inline void center(Vec3& value,const Mat4& transform,float nearDistance,float farDistance)
{
    const Real sum=add(wide(nearDistance),wide(farDistance));
    (void)store(sum); // ELF 083B12BD / 004947C3: non-popping scratch copy before halving
    value.x=0;value.y=0;value.z=store(mul(sum,wide(.5f)));
    const Real x=wide(value.x),y=wide(value.y),z=wide(value.z);
    const Real outX=add(add(add(mul(wide(transform.m[4]),y),mul(wide(transform.m[0]),x)),mul(wide(transform.m[8]),z)),wide(transform.m[12]));
    const Real outY=add(add(mul(wide(transform.m[9]),z),add(mul(wide(transform.m[5]),y),mul(wide(transform.m[1]),x))),wide(transform.m[13]));
    const Real outZ=add(add(mul(z,wide(transform.m[10])),add(mul(y,wide(transform.m[6])),mul(x,wide(transform.m[2])))),wide(transform.m[14]));
    value.x=store(outX);value.y=store(outY);value.z=store(outZ);
}
}}}
#endif
