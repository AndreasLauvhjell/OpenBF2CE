// [INFERRED] Private placement of dedicated rope-pull expressions.
#pragma once
#include "../../../Physics/ResponseArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rope_pull_arithmetic {
using namespace response_arithmetic;
// ELF 0817A3BA..0817A4C2 / 0817A4FB..0817A625: the first unit test stays
// live; subsequent tests store the signed difference before taking its absolute value.
inline Vec3 normalized(const Vector& value,bool spillTest)
{
    Vec3 saved=stored(value);
    const Real length=squaredXYZ(value);
    Real near=sub(length,wide(1));
    if(spillTest)near=wide(store(near));
    near=bf2x87::abs(near);
    if(!less(near,wide(FLT_EPSILON))){
        if(less(bf2x87::abs(length),wide(FLT_EPSILON)))saved={0,0,0};
        else saved=stored(times(load(saved),div(wide(1),root(length)))); // ELF SQRTF 0817A6F1 / 0817A69F / 0817A634
    }
    return saved;
}
// ELF 0817A590..0817A5F6: the X force product survives its copy; Y/Z reload theirs.
inline void addForce(Vec3& force,const Vec3& segment,const Vec3& pull)
{
    const Vector sum=plus(load(segment),load(pull));stored(sum);
    const Vector product=times(sum,wide(.08f));const Vec3 saved=stored(product);
    force.x=store(add(product.x,wide(force.x)));
    force.y=store(add(wide(saved.y),wide(force.y)));
    force.z=store(add(wide(saved.z),wide(force.z)));
}
}}}}
#endif
