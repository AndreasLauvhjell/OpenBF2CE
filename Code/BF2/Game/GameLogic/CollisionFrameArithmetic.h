// [INFERRED] Private helper placement for the dedicated collision-effect frame.
#pragma once
#include "../../Math/Mat4.h"
#include "../../Platform/X87Compat.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace collision_frame_arithmetic {
using namespace bf2x87;

inline Vec3 upAxis(Real x, Real y, Real z)
{
    Vec3 value={store(x),store(y),store(z)};
    const Real squared=add(add(mul(y,y),mul(x,x)),mul(z,z));
    // 080DF18F..080DF1B3: FABS precedes both float comparison copies.
    if (less(wide(store(bf2x87::abs(sub(squared,wide(1))))),wide(0x1p-23f))) return value;
    if (less(wide(store(bf2x87::abs(squared))),wide(0x1p-23f))) return Vec3{0,0,0};
    const Real inverse=div(wide(1),rootFloat(squared)); // ELF SQRTF 080DF3F2
    value.x=store(mul(wide(value.x),inverse));
    value.y=store(mul(wide(value.y),inverse));
    value.z=store(mul(inverse,wide(value.z)));
    return value;
}

inline Vec3 crossAxis(Real x, Real y, Real z)
{
    Vec3 value={store(x),store(y),store(z)};
    const Real squared=add(add(mul(y,y),mul(x,x)),mul(z,z));
    // 080DF23D stores the signed difference; the magnitude remains live at 080DF25D.
    if (less(bf2x87::abs(wide(store(sub(squared,wide(1))))),wide(0x1p-23f))) return value;
    if (less(bf2x87::abs(squared),wide(0x1p-23f))) return Vec3{0,0,0};
    const Real inverse=div(wide(1),rootFloat(squared)); // ELF SQRTF 080DF385
    value.x=store(mul(wide(value.x),inverse));
    value.y=store(mul(wide(value.y),inverse));
    value.z=store(mul(inverse,wide(value.z)));
    return value;
}

// The caller initializes identity before reading the possibly aliased inputs.
inline void build(Mat4& output,const Vec3& up,const Vec3& normal)
{
    const Real ux=wide(up.x),uy=wide(up.y),uz=wide(up.z);
    const Real nx=wide(normal.x),ny=wide(normal.y),nz=wide(normal.z);
    const Real dot=add(add(mul(uy,ny),mul(ux,nx)),mul(uz,nz));
    if (greater(bf2x87::abs(dot),wide(0.99989998f))) return;
    const Vec3 y=upAxis(ux,uy,uz);
    const Vec3 x=crossAxis(sub(mul(ny,uz),mul(nz,uy)),
                           sub(mul(nz,ux),mul(nx,uz)),
                           sub(mul(nx,uy),mul(ny,ux)));
    const Real zx=sub(mul(wide(x.y),uz),mul(wide(x.z),uy));
    const Real zy=sub(mul(wide(x.z),ux),mul(wide(x.x),uz));
    const Real zz=sub(mul(wide(x.x),uy),mul(wide(x.y),ux));
    output.m[4]=y.x;output.m[5]=y.y;output.m[6]=y.z;
    output.m[0]=x.x;output.m[1]=x.y;output.m[2]=x.z;
    output.m[8]=store(zx);output.m[9]=store(zy);output.m[10]=store(zz);
}
}}}}
#endif
