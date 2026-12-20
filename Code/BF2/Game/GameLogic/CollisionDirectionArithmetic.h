// [INFERRED] Private placement of dedicated collision-handler vector expressions.
#pragma once
#include "../../Platform/X87Compat.h"
#include "../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace collision_direction_arithmetic {
using namespace bf2x87;
// ELF 080DD6F0..080DD75D / 080DDAB9..080DDB26 / 0818C297..0818C300: lane copies do not
// narrow the norm. The stored comparison paths spill the signed near-unit
// difference before FABS; the live comparison paths retain it.
inline Vec3 normal(const Vec3& value,bool spillUnitDifference=true,bool forwardSum=false)
{
    const Real x=wide(value.x),y=wide(value.y),z=wide(value.z);
    Vec3 result;
    result.x=store(x);const Real xx=mul(x,x);
    result.y=store(y);const Real yy=mul(y,y);
    result.z=store(z);const Real zz=mul(z,z);
    const Real squared=forwardSum?add(add(xx,yy),zz):add(zz,add(yy,xx));
    const Real difference=sub(squared,wide(1));
    // ELF 080DDE78/080DDEDE keeps both unit differences live.
    const Real compared=spillUnitDifference?wide(store(difference)):difference;
    if(quietGreater(wide(0x1p-23f),bf2x87::abs(compared)))return result;
    if(quietGreater(wide(0x1p-23f),bf2x87::abs(squared)))return {0,0,0};
    const Real inverse=div(wide(1),rootFloat(squared)); // ELF SQRTF 080DDA75 / 080DDDD8 / 0818C4A6 / 080DE29A / 080DE230 / 080DE8D5 / 080DE868 / 080DEE75 / 080DEE1B
    result.x=store(mul(wide(result.x),inverse));
    result.y=store(mul(wide(result.y),inverse));
    result.z=store(mul(inverse,wide(result.z)));
    return result;
}
// ELF 080DD791..080DD7BA / 080DDB61..080DDB8A.
inline Vec3 contact(const Vec3& offset,const Vec3& position,bool zFirst=false)
{
    if(zFirst){
        // ELF 080DE140..080DE159 publishes Z before X and Y.
        const Real z=add(wide(offset.z),wide(position.z));
        const Real x=add(wide(offset.x),wide(position.x)),y=add(wide(offset.y),wide(position.y));
        Vec3 out;out.z=store(z);out.x=store(x);out.y=store(y);return out;
    }
    const Real x=add(wide(offset.x),wide(position.x)),y=add(wide(offset.y),wide(position.y));
    const Real z=add(wide(offset.z),wide(position.z));
    return {store(x),store(y),store(z)};
}
}}}}
#endif
