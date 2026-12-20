// [INFERRED] Private placement of the dedicated collision damage expressions.
#pragma once
#include "CollisionDirectionArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace collision_impact_arithmetic {
using namespace bf2x87;
// ELF 080DDF20..080DDF45: the normalized dot remains live until its absolute-value store.
inline float incidence(const Vec3& a,const Vec3& b)
{
    const Real dot=add(add(mul(wide(a.y),wide(b.y)),mul(wide(a.x),wide(b.x))),mul(wide(a.z),wide(b.z)));
    return store(bf2x87::abs(dot));
}
// ELF 080DDF48..080DDF79 / 080DE1EC..080DE1F4: test the stored root copy.
inline float speed(const Vec3& value)
{
    const Real squared=add(add(mul(wide(value.x),wide(value.x)),mul(wide(value.y),wide(value.y))),mul(wide(value.z),wide(value.z)));
    float result=store(squareRoot(squared)); // ELF 080DDF62
    if(isNaN(wide(result)))result=std::sqrt(store(squared)); // ELF SQRTF 080DE1EF / 080DEDDC
    return result;
}
// ELF 080DE06D..080DE073: unordered selects the saved incidence.
inline float angle(float value,float incidence)
{return store(quietGreater(wide(value),wide(incidence))?wide(value):wide(incidence));}
// ELF 080DE08A..080DE0A9 / 080DE1C5..080DE1D2: store only after the product.
inline float speedTerm(float speed,float limit,bool soldier)
{
    return store(soldier?mul(sub(wide(speed),wide(limit)),wide(speed)):mul(wide(speed),wide(speed)));
}
// ELF 080DE0D7..080DE10B: association is material * (angle * stored speed term).
inline float damage(float material,float angle,float speed)
{return store(mul(wide(material),mul(wide(angle),wide(speed))));}
// ELF 080DE41E..080DE45E: compare the live excess; unordered takes the zero arm.
inline float excessSpeed(const Vec3& value,float limit)
{
    const Real squared=add(add(mul(wide(value.x),wide(value.x)),mul(wide(value.y),wide(value.y))),mul(wide(value.z),wide(value.z)));
    const Real excess=sub(rootFloat(squared),wide(limit)); // ELF SQRTF 080DE82C
    return quietGreater(excess,wide(0))?store(excess):0.f;
}
// ELF 080DE53F..080DE556 / 080DE74B: the exponent chain and speed modifier share one store.
inline float objectSpeedTerm(float excess,float modifier,bool cubic)
{
    Real power=mul(wide(excess),wide(excess));if(cubic)power=mul(power,wide(excess));
    return store(mul(wide(modifier),power));
}
// ELF 080DE57F..080DE5D0: no product is stored before the damage slot.
inline float objectDamage(float material,float isObject,float cosineSquared,float speed,float mass)
{
    Real product=mul(wide(isObject),wide(cosineSquared));product=mul(wide(speed),product);
    product=mul(product,wide(mass));return store(mul(wide(material),product));
}
// ELF 080DED83..080DEDC7: first velocity's squared length is copied before the second callback.
inline Real squaredSpeed(const Vec3& value)
{return add(add(mul(wide(value.x),wide(value.x)),mul(wide(value.y),wide(value.y))),mul(wide(value.z),wide(value.z)));}
inline bool overtakes(float firstSquared,const Vec3& second)
{return quietGreater(wide(firstSquared),squaredSpeed(second));}
// ELF 080DEB91..080DEBDD: the mass and material products remain live.
inline float soldierDamage(float speed,float mass,float material)
{return store(mul(mul(wide(speed),wide(mass)),wide(material)));}
// ELF 080DCCBC..080DCCE3: live ratio comparisons; unordered selects the lower bound.
inline float massModifier(float numerator,float denominator)
{
    if(!quietGreater(wide(denominator),wide(0)))return 1.f;
    Real ratio=div(wide(numerator),wide(denominator));
    if(quietGreater(ratio,wide(3.f)))ratio=wide(3.f);
    if(!quietGreater(ratio,wide(.3f)))ratio=wide(.3f);
    return store(ratio);
}
}}}}
#endif
