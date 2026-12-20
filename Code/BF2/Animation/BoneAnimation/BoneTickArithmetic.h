// Native dedicated arithmetic for bone blending and inverse-kinematics projection.
// [CHOSEN, not recovered] Helper factoring; the cited ELF determines the operations.
#ifndef BF2_ANIMATION_BONETICKARITHMETIC_H
#define BF2_ANIMATION_BONETICKARITHMETIC_H
#include "../../Platform/X87Compat.h"
#include "../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace anim { namespace bone_tick_arithmetic {
using namespace hfe;
using namespace bf2x87;
// ELF 0834ED05..0834ED5B, 0834EBAB..0834EC1F, 0834EAE9..0834EB4B.
inline float blend(float a,float b,float weight)
{ return store(add(wide(a),mul(sub(wide(b),wide(a)),wide(weight)))); }
inline Vec3 blend(const Vec3& a,const Vec3& b,float weight)
{ return {blend(a.x,b.x,weight),blend(a.y,b.y,weight),blend(a.z,b.z,weight)}; }
inline Real squared(Real x,Real y,Real z)
{ return add(add(mul(x,x),mul(y,y)),mul(z,z)); }
// ELF 0834C290..0834C2CB: the deltas and segment root remain live.
inline Real segment(const Vec3& end,const Vec3& middle)
{ return rootFloat(squared(sub(wide(end.x),wide(middle.x)),sub(wide(end.y),wide(middle.y)),sub(wide(end.z),wide(middle.z)))); }
// ELF 0834C303..0834C48C. The first unit-delta test is live; the second
// tests a float scratch. Either fallback call spills the live segment length.
inline Vec3 project(const Vec3& start,const Vec3& origin,Real& length,bool storedUnitDelta)
{
    const Real x=sub(wide(start.x),wide(origin.x)),y=sub(wide(start.y),wide(origin.y)),z=sub(wide(start.z),wide(origin.z));
    Vec3 direction={store(x),store(y),store(z)};
    const Real sum=squared(x,y,z),epsilon=wide(1.1920929e-7f);
    Real unitDelta=sub(sum,wide(1));
    if(storedUnitDelta) unitDelta=wide(store(unitDelta));
    if(!greater(epsilon,bf2x87::abs(unitDelta))) {
        if(greater(epsilon,bf2x87::abs(sum))) direction={0,0,0};
        else {
            const Real divisor=rootFloat(sum); // sqrtf fallbacks 0834CC11 / 0834CB9F
            if(isNaN(divisor)) {
                length=wide(store(length)); // 0834CC00 / 0834CB96
            }
            const Real inverse=div(wide(1),divisor);
            direction={store(mul(wide(direction.x),inverse)),store(mul(wide(direction.y),inverse)),store(mul(wide(direction.z),inverse))};
        }
    }
    return {store(add(mul(wide(direction.x),length),wide(origin.x))),
        store(add(mul(wide(direction.y),length),wide(origin.y))),
        store(add(mul(wide(direction.z),length),wide(origin.z)))};
}
// ELF 0834C765..0834C7C7 / 0834CA2B..0834CA8C.
inline float translation(float x,float y,float z,float px,float py,float pz,float position)
{ return store(add(add(add(mul(wide(x),wide(px)),mul(wide(y),wide(py))),mul(wide(z),wide(pz))),wide(position))); }
} } }
#endif
#endif
