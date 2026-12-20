// [INFERRED] Private placement of dedicated projectile-collision expressions.
#pragma once
#include "CollisionDirectionArithmetic.h"
#include <cstdint>
#include <cstring>
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace projectile_collision_arithmetic {
using namespace bf2x87;
struct Prelude {Vec3 direction;float incidence;bool impact;};
// ELF 080DCD01..080DCE68: normalization keeps the signed unit difference
// live; incidence has three float stores, while the raw impact tests stay live.
inline Prelude prepare(const Vec3& velocity,const Vec3& normal)
{
    const Real x=wide(velocity.x),y=wide(velocity.y),z=wide(velocity.z);
    Vec3 direction{store(x),store(y),store(z)};
    const Real square=add(add(mul(y,y),mul(x,x)),mul(z,z));
    if(!quietGreater(wide(FLT_EPSILON),bf2x87::abs(sub(square,wide(1)))))
    {
        if(quietGreater(wide(FLT_EPSILON),bf2x87::abs(square)))direction={0,0,0};
        else
        {
            const Real inverse=div(wide(1),rootFloat(square)); // ELF SQRTF 080DD68F
            direction={store(mul(wide(direction.x),inverse)),store(mul(wide(direction.y),inverse)),store(mul(inverse,wide(direction.z)))};
        }
    }
    const Real nx=wide(normal.x),ny=wide(normal.y),nz=wide(normal.z);
    const float savedNormalX=store(nx);
    float incidence=store(mul(nx,wide(direction.x)));
    incidence=store(add(mul(ny,wide(direction.y)),wide(incidence)));
    incidence=store(add(mul(nz,wide(direction.z)),wide(incidence)));
    std::uint32_t bits;std::memcpy(&bits,&incidence,4);bits^=0x80000000u;std::memcpy(&incidence,&bits,4);
    const Real speed=rootFloat(add(add(mul(x,x),mul(y,y)),mul(z,z))); // ELF SQRTF 080DD607
    const Real dot=add(mul(nz,z),add(mul(x,wide(savedNormalX)),mul(ny,y)));
    return {direction,incidence,quietGreater(wide(-.5f),dot)||quietGreater(speed,wide(10))};
}
// ELF 080DD584..080DD5D8 recomputes this after the tick callback and
// stores the root before querying the minimum detonation speed.
inline float detonationSpeed(const Vec3& velocity)
{
    const Real x=wide(velocity.x),y=wide(velocity.y),z=wide(velocity.z);
    return store(rootFloat(add(add(mul(x,x),mul(y,y)),mul(z,z)))); // ELF SQRTF 080DD5EA
}
// ELF 080DCFCC..080DD00B: unordered chooses incidence; only the final
// angle term spills before the material callback.
inline float angleTerm(float angle,float incidence,float choke)
{
    Real value=quietGreater(wide(angle),wide(incidence))?wide(angle):wide(incidence);
    value=add(value,wide(.44999999f));if(quietGreater(value,wide(1)))value=wide(1);
    return store(sub(wide(1),mul(sub(wide(1),mul(value,value)),wide(choke))));
}
// ELF 080DD014..080DD022: base/angle and material products share one store.
inline float damage(float material,float term,float base)
{return store(mul(wide(material),mul(wide(term),wide(base))));}
}}}}
#endif
