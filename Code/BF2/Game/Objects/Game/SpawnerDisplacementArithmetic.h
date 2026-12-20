// [INFERRED] Private placement of dedicated spawner displacement expressions.
#pragma once
#include "../../../Physics/ResponseArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace spawner_displacement_arithmetic {
using namespace response_arithmetic;
struct Displacement {Vec3 delta;float distance;};
// ELF 081907C4..08190830: difference copies do not feed the norm; the root
// has a float store before its unordered test.
inline Displacement displacement(const Vec3& origin,const Vec3& position)
{
    const Vector from=load(origin);stored(from);
    const Vector to=load(position);stored(to);
    const Real x=sub(to.x,from.x),y=sub(to.y,from.y),z=sub(to.z,from.z);
    const Vec3 saved{store(x),store(y),store(z)};
    const Real sum=add(mul(z,z),add(mul(y,y),mul(x,x)));
    float distance=store(squareRoot(sum));
    if(isNaN(wide(distance)))distance=std::sqrt(store(sum)); // ELF SQRTF 08190E87
    return {saved,distance};
}
// ELF 08190873..081908AC / 08190A1A..08190A59: signed unit difference
// has a float store; the magnitude and reciprocal keep their extended values.
inline Vec3 normalized(Vec3 value,Real square)
{
    const Real epsilon=wide(FLT_EPSILON);
    if(quietGreater(epsilon,bf2x87::abs(wide(store(sub(square,wide(1)))))))return value;
    if(quietGreater(epsilon,bf2x87::abs(square)))return {0,0,0};
    return stored(times(load(value),div(wide(1),rootFloat(square)))); // ELF SQRTF 08190E72 / 08190DF9
}
// ELF 08190847..08190871: the saved delta is flattened before its norm.
inline Vec3 horizontal(Vec3 value)
{
    value.y=0;const Real x=wide(value.x),z=wide(value.z);
    return normalized(value,add(mul(z,z),add(mul(x,x),wide(0))));
}
// ELF 081908C8..0819090F: the push stays live through its products and additions.
inline Vec3 pushed(const Vec3& position,const Vec3& direction,float inner,float distance)
{
    const Real scale=sub(wide(inner),wide(distance));
    const Vector product{mul(scale,wide(direction.x)),mul(wide(direction.y),scale),mul(wide(direction.z),scale)};stored(product);
    return stored(plus(product,load(position)));
}
// ELF 08190977..0819099E: flatten before the bounding-radius callback.
inline Vec3 flatDifference(const Vec3& position,const Vec3& origin)
{return {store(sub(wide(position.x),wide(origin.x))),0,store(sub(wide(position.z),wide(origin.z)))};}
struct Step {Vec3 direction;float budget;};
// ELF 081909AA..08190A76: the enlarged radius stores before the live root;
// its subtraction then stores before a differently associated normalization.
inline Step step(const Vec3& direction,float radius)
{
    const Real x=wide(direction.x),y=wide(direction.y),z=wide(direction.z);
    const float limit=store(add(wide(radius),wide(.5f)));
    const Real distance=rootFloat(add(add(mul(x,x),mul(y,y)),mul(z,z))); // ELF SQRTF 08190E14
    const float budget=store(sub(wide(limit),distance));
    return {normalized(direction,add(mul(z,z),add(mul(y,y),mul(x,x)))),budget};
}
// ELF 08190AD3..08190B3C: both SSE integer conversions store as float;
// the quotient and scaled distance do not store before the position products.
inline Vec3 stepPosition(const Vec3& direction,const Vec3& start,float budget,int tries,int attempt)
{
    const Real scale=mul(div(wide(budget),wide(static_cast<float>(tries))),wide(static_cast<float>(attempt)));
    const Vector product{mul(wide(direction.x),scale),mul(wide(direction.y),scale),mul(scale,wide(direction.z))};stored(product);
    const Real x=add(product.x,wide(start.x)),y=add(product.y,wide(start.y)),z=add(product.z,wide(start.z));
    const float sy=store(y),sx=store(x),sz=store(z);return {sx,sy,sz};
}
// ELF 08190BAA..08190C1E: only the X difference stores before FABS;
// all three current-position lanes are loaded before any comparison.
inline bool unmoved(const Vec3& start,const Vec3& now)
{
    const Real x=wide(now.x),y=wide(now.y),z=wide(now.z),epsilon=wide(FLT_EPSILON);
    const Real dx=bf2x87::abs(wide(store(sub(wide(start.x),x))));
    if(isNaN(dx)||quietGreater(dx,epsilon))return false;
    const Real dy=bf2x87::abs(sub(wide(start.y),y));
    if(isNaN(dy)||quietGreater(dy,epsilon))return false;
    const Real dz=bf2x87::abs(sub(wide(start.z),z));
    return !isNaN(dz)&&!quietGreater(dz,epsilon);
}
}}}}
#endif
