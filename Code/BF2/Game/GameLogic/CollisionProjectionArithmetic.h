// [INFERRED] Private placement of the dedicated collision attribution arithmetic.
#pragma once
#include "../../Platform/X87Compat.h"
#include "../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace collision_projection_arithmetic {
using namespace bf2x87;
// ELF 080DF595..080DF720: the first projection tests a float magnitude copy;
// the second tests the live magnitude. Both divide by their live squared length.
inline bool selfProjectionFaster(const Vec3& self,const Vec3& other,const Vec3& contact)
{
    const Real x=wide(contact.x),y=wide(contact.y),z=wide(contact.z);
    const auto squared=[&](){return add(add(mul(y,y),mul(x,x)),mul(z,z));};
    const auto projection=[&](const Vec3& velocity,Real length,bool first){
        const Real numerator=add(add(mul(wide(velocity.x),x),mul(wide(velocity.y),y)),mul(wide(velocity.z),z));
        const Real scale=div(numerator,length);
        return Vec3{store(mul(x,scale)),store(mul(y,scale)),store(first?mul(scale,z):mul(z,scale))};
    };
    const Real firstLength=squared();
    const Real copiedMagnitude=bf2x87::abs(wide(store(firstLength))); // ELF 080DF5AF
    Vec3 first{0,0,0};
    if(!ordered(wide(0x1p-23f),copiedMagnitude) || wide(0x1p-23f)<copiedMagnitude)
        first=projection(self,firstLength,true);
    const Real secondLength=squared(),magnitude=bf2x87::abs(secondLength);
    Vec3 second{0,0,0};
    if(!ordered(wide(0x1p-23f),magnitude) || wide(0x1p-23f)<magnitude)
        second=projection(other,secondLength,false);
    const auto norm=[](const Vec3& v){return add(add(mul(wide(v.x),wide(v.x)),mul(wide(v.y),wide(v.y))),mul(wide(v.z),wide(v.z)));};
    Real a=rootFloat(norm(first)); // ELF SQRTF 080DF69A
    const Real secondSquared=norm(second);Real b=squareRoot(secondSquared);
    if(isNaN(b)){
        a=wide(store(a)); // ELF 080DF683, before the second fallback call
        b=wide(std::sqrt(store(secondSquared))); // ELF SQRTF 080DF689
    }
    return quietGreater(a,b);
}
}}}}
#endif
