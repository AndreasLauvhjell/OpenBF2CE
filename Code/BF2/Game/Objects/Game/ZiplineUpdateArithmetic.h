// [INFERRED] Placement of the dedicated ELF's container update expressions.
#pragma once
#include "TraversalArithmetic.h"
#include "ZiplineEntryArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace zipline_update_arithmetic {
using namespace bf2x87;
// ELF 081D3800..081D38DE: acceleration and integrated components stay live
// through the speed calculation, despite their intervening vector stores.
inline float integrate(Vec3& accumulated,const Vec3& direction,float dt)
{
    const Real x=wide(direction.x),y=wide(direction.y),z=wide(direction.z);
    const Real slope=bf2x87::abs(add(mul(wide(0),z),add(mul(wide(0.98000002f),y),mul(x,wide(0)))));
    const Real ax=mul(x,slope),ay=mul(slope,y),az=mul(z,slope);
    store(ax);store(ay);store(az);
    const Real dx=mul(ax,wide(dt)),dy=mul(ay,wide(dt)),dz=mul(az,wide(dt));
    store(dx);store(dy);store(dz);
    const Real nx=add(dx,wide(accumulated.x)),ny=add(dy,wide(accumulated.y)),nz=add(dz,wide(accumulated.z));
    accumulated.x=store(nx);accumulated.z=store(nz);accumulated.y=store(ny);
    return store(traversal_arithmetic::root(add(add(mul(nx,nx),mul(ny,ny)),mul(nz,nz)))); // ELF SQRTF 081D3A4F
}
// ELF 081D36A0..081D3718: fromStart has spilled, while along and products have not.
inline Vec3 projected(const Vec3& start,const Vec3& direction,const Vec3& fromStart,float length)
{
    Real along=add(add(mul(wide(direction.y),wide(fromStart.y)),mul(wide(direction.x),wide(fromStart.x))),
                   mul(wide(direction.z),wide(fromStart.z)));
    if (greater(along,wide(length))) along=wide(length);
    const Real x=mul(wide(direction.x),along),y=mul(wide(direction.y),along),z=mul(wide(direction.z),along);
    store(x);store(y);store(z);
    return {store(add(x,wide(start.x))),store(add(y,wide(start.y))),store(add(z,wide(start.z)))};
}
} } } }
#endif
