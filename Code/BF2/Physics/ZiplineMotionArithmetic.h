// [INFERRED] Placement for native dedicated zipline expressions.
#pragma once
#include "SoldierPoseArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace zipline_motion_arithmetic {
using namespace bf2x87;
inline Real square(Real x,Real y,Real z) { return add(mul(z,z),add(mul(y,y),mul(x,x))); }
// ELF 081CF240..081CF2B8 / 081CF47F..081CF500.
inline Vec3 searchDirection(const Vec3& basis,int radius)
{
    const Real n=add(wide(radius),wide(1));
    const Real x=mul(wide(basis.x),wide(.4f)),y=mul(wide(basis.y),wide(.4f)),z=mul(wide(.4f),wide(basis.z));
    store(x);store(y);store(z);
    const Real dx=mul(x,n),dy=mul(y,n),dz=mul(n,z);
    store(dx);store(dy);store(dz);
    return {store(dx),store(dy),store(dz)};
}
// ELF 081CF6EF..081CF72A: the Y sum does not reload its published copy.
inline Vec3 searchPosition(const Vec3& shelf,const Vec3& direction,bool lift)
{
    Real y=add(wide(direction.y),wide(shelf.y));
    const Real x=add(wide(direction.x),wide(shelf.x)),z=add(wide(direction.z),wide(shelf.z));
    if(!lift)return {store(x),store(y),store(z)};
    store(y);y=add(y,wide(.9f));store(x);store(z);
    const float savedX=store(x),savedZ=store(z),savedY=store(y);
    return {savedX,savedY,savedZ};
}
// ELF 081CF75B..081CF800 / 081CFA85..081CFB5F: retain the literal Y-Y.
inline bool besideLadder(const Vec3& shelf,const Vec3& direction,const Vec3& ladder)
{
    const Real x=add(wide(direction.x),wide(shelf.x)),y=add(wide(direction.y),wide(shelf.y)),z=add(wide(direction.z),wide(shelf.z));
    store(x);store(y);store(z);
    const Real dx=sub(x,wide(ladder.x)),dy=sub(y,y),dz=sub(z,wide(ladder.z));
    store(dx);store(dy);store(dz);
    return quietGreater(wide(.6f),drag_arithmetic::root(square(dx,dy,dz))); // ELF SQRTF 081CF828 / 081CFB5A
}
// ELF 081CFED1..081CFF2F: differences and both squared distances stay live.
inline bool reversed(const Vec3& origin,const Vec3& end,const Vec3& soldier)
{
    return greater(square(sub(wide(origin.x),wide(soldier.x)),sub(wide(origin.y),wide(soldier.y)),sub(wide(origin.z),wide(soldier.z))),
        square(sub(wide(end.x),wide(soldier.x)),sub(wide(end.y),wide(soldier.y)),sub(wide(end.z),wide(soldier.z))));
}
// ELF 081CFF72..081D0121. The normalization fallback alone spills radial.
inline Vec3 attachment(Vec3& start,Real startY,const Vec3& end,const Vec3& soldier,Real& delta)
{
    Real radial=drag_arithmetic::root(square(sub(wide(start.x),wide(soldier.x)),sub(startY,wide(soldier.y)),sub(wide(start.z),wide(soldier.z))));
    start.y=store(startY);
    const Real x=sub(wide(end.x),wide(start.x)),y=sub(wide(end.y),wide(start.y)),z=sub(wide(end.z),wide(start.z));
    Vec3 direction{store(x),store(y),store(z)};
    const Real sq=square(x,y,z),epsilon=wide(0.00000011920929f);
    if (!greater(epsilon,bf2x87::abs(sub(sq,wide(1))))) {
        if (greater(epsilon,bf2x87::abs(sq))) direction={0,0,0};
        else {
            Real root=squareRoot(sq);
            if (isNaN(root)) { radial=wide(store(radial));root=wide(::sqrtf(store(sq))); }
            const Real inv=div(wide(1),root);
            direction={store(mul(wide(direction.x),inv)),store(mul(wide(direction.y),inv)),store(mul(wide(direction.z),inv))};
        }
    }
    const Real cy=add(mul(wide(direction.y),radial),wide(start.y));
    delta=sub(cy,wide(end.y));
    return {store(add(mul(wide(direction.x),radial),wide(start.x))),store(cy),store(add(mul(wide(direction.z),radial),wide(start.z)))};
}
// ELF 081D072E..081D0797: the first root consumes unrounded differences.
inline float lineLength(Vec3& direction,const Vec3& start,const Vec3& end)
{
    const Real x=sub(wide(end.x),wide(start.x)),y=sub(wide(end.y),wide(start.y)),z=sub(wide(end.z),wide(start.z));
    direction={store(x),store(y),store(z)};
    return store(drag_arithmetic::root(square(x,y,z)));
}
// ELF 081D07D5..081D0905 / 081D0AB5..081D0AEA: normalized X reloads;
// normalized Y/Z and the projection stay live through both candidate stores.
inline Vec3 detached(Vec3& candidate,Vec3 direction,const Vec3& relative,const Vec3& start,float length)
{
    Real x=wide(direction.x),y=wide(direction.y),z=wide(direction.z);
    const Real sq=add(add(mul(x,x),mul(y,y)),mul(z,z)),epsilon=wide(0.00000011920929f);
    if (!greater(epsilon,bf2x87::abs(wide(store(sub(sq,wide(1))))))) {
        if (greater(epsilon,bf2x87::abs(sq))) x=y=z=wide(0);
        else {
            const Real inv=div(wide(1),drag_arithmetic::root(sq));
            x=wide(store(mul(x,inv)));y=mul(y,inv);z=mul(z,inv);
        }
    }
    Real p=add(add(mul(y,wide(relative.y)),mul(x,wide(relative.x))),mul(z,wide(relative.z)));
    if (greater(p,wide(length))) p=wide(length);
    x=add(mul(x,p),wide(start.x));y=add(mul(y,p),wide(start.y));z=add(mul(z,p),wide(start.z));
    candidate={store(x),store(y),store(z)};
    return {store(add(x,wide(0))),store(add(y,wide(-1.5f))),store(add(z,wide(0)))};
}
} } } }
#endif
