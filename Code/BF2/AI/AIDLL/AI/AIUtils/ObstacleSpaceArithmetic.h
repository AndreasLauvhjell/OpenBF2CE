// Dedicated obstacle projection with the ELF's selective dot-product stores.
#ifndef BF2_AI_OBSTACLESPACEARITHMETIC_H
#define BF2_AI_OBSTACLESPACEARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace obstacle_space_arithmetic {
using bf2x87::wide;
using R=bf2x87::Real;

// Shorten the front or back clearance at a sphere crossing the heading line.
// Offsets stay live; the first two dot stages spill, and only the sign test
// sees the live third stage. Both roots stay live through their consumers.
inline void update(const Vec3& position,const Vec3& origin,const Vec3& direction,
                   float radius,float& front,float& back)
{
    const R x=wide(position.x)-wide(origin.x);
    const R y=wide(position.y)-wide(origin.y);
    const R z=wide(position.z)-wide(origin.z);
    bf2x87::store(x); bf2x87::store(y); bf2x87::store(z);
    const float first=bf2x87::store(wide(direction.x)*x);
    const float second=bf2x87::store(wide(direction.y)*y+wide(first));
    const R along=wide(direction.z)*z+wide(second);
    const bool positive=along>wide(0);
    const float storedAlong=bf2x87::store(along);
    float& bound=positive ? front : back;
    const R signedAlong=positive ? wide(storedAlong) : -wide(storedAlong);
    if (signedAlong>wide(radius)+wide(bound)) return;
    const R px=wide(direction.x)*wide(storedAlong);
    const R py=wide(direction.y)*wide(storedAlong);
    const R pz=wide(direction.z)*wide(storedAlong);
    bf2x87::store(px); bf2x87::store(py); bf2x87::store(pz);
    const R dx=x-px,dy=y-py,dz=z-pz;
    bf2x87::store(dx); bf2x87::store(dy); bf2x87::store(dz);
    const R distance=bf2x87::rootFloat((dy*dy+dx*dx)+dz*dz);
    if (distance>wide(radius)) return;
    const R half=bf2x87::rootFloat(wide(radius)*wide(radius)-distance*distance);
    const R space=signedAlong-half;
    if (!(space>wide(bound))) bound=bf2x87::store(space);
}
}}}}
#endif
#endif
