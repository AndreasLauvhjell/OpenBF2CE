// [INFERRED] Private placement of dedicated bundle launch expressions.
#pragma once
#include "../../../Physics/ResponseArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace bundle_launch_arithmetic {
using namespace response_arithmetic;
// ELF 081D7699..081D76C4: the doubled radius is stored before the position callback.
inline float doubledRadius(float value){return store(add(wide(value),wide(value)));}
inline Vec3 raised(const Vec3& position,float radius)
{return {position.x,store(add(wide(radius),wide(position.y))),position.z};}
// ELF 081D76DC..081D777C: differences feed the live norm; normalization
// scales their float copies. The signed unit difference is stored before FABS.
inline Vec3 launch(const Vec3& position,const Vec3& rootPosition)
{
    const Vector delta=difference(position,rootPosition);Vec3 result=stored(delta);
    const Real length=squaredXYZ(delta);
    const Real difference=wide(store(sub(length,wide(1))));
    if(!less(bf2x87::abs(difference),wide(FLT_EPSILON))){
        if(less(bf2x87::abs(length),wide(FLT_EPSILON)))result={0,0,0};
        else result=stored(times(load(result),div(wide(1),root(length)))); // ELF SQRTF 081D78E4
    }
    return stored(times(load(result),wide(10)));
}
}}}}
#endif
