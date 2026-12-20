// [INFERRED] Private placement of dedicated rope dismount expressions.
#pragma once
#include "TraversalArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rope_dismount_arithmetic {
using namespace bf2x87;
// ELF 0817BCC0..0817BD3E / 0817BEFC..0817BF76: radius products
// survive their copies, then the count products have two float copies each.
inline Vec3 direction(const Vec3& basis,float radius,int index)
{
    const Real scale=wide(radius);
    const Real x=mul(wide(basis.x),scale),y=mul(wide(basis.y),scale),z=mul(scale,wide(basis.z));
    store(x);store(y);store(z);
    const Real count=add(wide(index),wide(1));
    const Real dx=mul(x,count),dy=mul(y,count),dz=mul(count,z);
    store(dx);store(dy);store(dz);return {store(dx),store(dy),store(dz)};
}
// ELF 0817C463..0817C497 / 0817C1BE..0817C208 / 0817C21E..0817C26D.
inline Vec3 candidate(const Vec3& shelf,const Vec3& direction)
{return {store(add(wide(direction.x),wide(shelf.x))),store(add(wide(direction.y),wide(shelf.y))),store(add(wide(direction.z),wide(shelf.z)))};}
struct LinkDirections {Vec3 start,end;};
// ELF 0817C01F..0817C0DD / 0817C516..0817C5D4: both link
// directions consume live candidate sums despite their float copies.
inline LinkDirections linkDirections(const Vec3& shelf,const Vec3& direction,const Vec3& start,const Vec3& end)
{
    const Real x=add(wide(direction.x),wide(shelf.x)),y=add(wide(direction.y),wide(shelf.y)),z=add(wide(direction.z),wide(shelf.z));
    store(x);store(y);store(z);
    const Real sx=sub(x,wide(start.x)),sy=sub(y,wide(start.y)),sz=sub(z,wide(start.z));
    store(sx);store(sy);store(sz);const Vec3 fromStart{store(sx),store(sy),store(sz)};
    const Real ex=sub(x,wide(end.x)),ey=sub(y,wide(end.y)),ez=sub(z,wide(end.z));
    store(ex);store(ey);store(ez);return {fromStart,{store(ex),store(ey),store(ez)}};
}
// ELF 0817C388..0817C43D / 0817C865..0817C91A: preserve the
// candidate's literal Y-Y and the live Z+(Y+X) norm through the threshold.
inline bool besideLadder(const Vec3& shelf,const Vec3& direction,const Vec3& ladder)
{
    const Real x=add(wide(direction.x),wide(shelf.x)),y=add(wide(direction.y),wide(shelf.y)),z=add(wide(direction.z),wide(shelf.z));
    store(x);store(y);store(z);
    const Real dx=sub(x,wide(ladder.x)),dy=sub(y,y),dz=sub(z,wide(ladder.z));
    store(dx);store(dy);store(dz);
    return quietGreater(wide(.6f),rootFloat(add(mul(dz,dz),add(mul(dy,dy),mul(dx,dx))))); // ELF SQRTF 0817C455 / 0817C932
}
// ELF 0817C30D..0817C358 / 0817C804..0817C84F: publish the
// unlifted Y copy but retain its live value through the final member-offset add.
inline Vec3 finish(const Vec3& shelf,const Vec3& direction,const float& offset)
{
    const Real x=add(wide(direction.x),wide(shelf.x)),y=add(wide(direction.y),wide(shelf.y)),z=add(wide(direction.z),wide(shelf.z));
    store(x);store(y);store(z);Vec3 result;
    result.y=store(y);result.x=store(x);result.z=store(z);result.y=store(add(y,wide(offset)));return result;
}
}}}}
#endif
