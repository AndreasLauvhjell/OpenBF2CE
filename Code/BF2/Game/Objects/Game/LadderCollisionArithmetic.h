// [INFERRED] Private placement of dedicated ladder collision expressions.
#pragma once
#include "../../../Physics/ResponseArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace ladder_collision_arithmetic {
using namespace response_arithmetic;
// ELF 08189A0F..08189A1C: both inputs spill before the top-height callback.
inline float snapLower(float bottom,float marginal){return store(add(wide(bottom),wide(marginal)));}
inline float snapDropped(float y){return store(sub(wide(y),wide(1)));}
// ELF 08189A24..08189A4C: unordered upper comparison retains dropped Y;
// unordered lower comparison selects the lower bound. The top copy is quiet.
inline float snapHeight(float lower,float dropped,float top)
{
    const float savedTop=store(wide(top));
    const float upper=greater(wide(dropped),wide(savedTop))?savedTop:dropped;
    return greater(wide(upper),wide(lower))?upper:lower;
}
// ELF 08189AC2..08189ADA: multiply by minus one before the float store.
inline Vec3 down(float magnitude){return {0,store(mul(wide(-1),wide(magnitude))),0};}
// ELF 08189AFE..08189BCF: Y/Z are quiet copies, X is a sign-bit copy until loaded.
inline Vec3 away(const Vec3& forward,float offset)
{
    Vec3 value{-forward.x,store(-wide(forward.y)),store(-wide(forward.z))};
    const Real length=squaredXYZ(load(value));
    if(!less(bf2x87::abs(wide(store(sub(length,wide(1))))),wide(FLT_EPSILON))){
        if(less(bf2x87::abs(length),wide(FLT_EPSILON)))value={0,0,0};
        else value=stored(times(load(value),div(wide(1),root(length)))); // ELF SQRTF 0818A4A4
    }
    return stored(times(load(value),wide(offset)));
}
// ELF 08189D90..08189EA5: target Y adds the live (.2 + up) sum to the live base.
inline void upRay(const Vec3& start,const Vec3& away,float up,bool container,Vec3& from,Vec3& direction)
{
    const Vector base=plus(load(start),load(away));from=stored(base);
    if(container)from={store(add(base.x,wide(0))),store(add(base.y,wide(up))),store(add(base.z,wide(0)))};
    const Vector target{add(base.x,wide(0)),add(base.y,add(wide(.2f),wide(up))),add(wide(0),base.z)};
    stored(base);stored(target);direction=stored(minus(target,load(from)));
}
// ELF 0818A34C..0818A38A: all components add, including zero X/Z.
inline Vec3 secondStart(const Vec3& start,float up)
{return stored(plus(Vector{wide(0),wide(up),wide(0)},load(start)));}
// ELF 08189FE8..0818A007: quotient copy does not narrow the following subtraction.
inline float fallbackFactor(float distance,float span,float minimum)
{
    const Real quotient=div(wide(distance),wide(span));store(quotient);
    const Real candidate=sub(wide(1),quotient);
    return store(greater(candidate,wide(minimum))?candidate:wide(minimum));
}
// ELF 0818A03E..0818A084: scale and forward products stay live until subtraction.
inline Vec3 fallbackDirection(const Mat4& transform,const Vec3& away,float factor,float offset)
{
    const Real scale=mul(wide(factor),wide(offset));
    const Vector forward{mul(wide(transform.m[8]),scale),mul(wide(transform.m[9]),scale),mul(scale,wide(transform.m[10]))};
    stored(forward);return stored(minus(forward,load(away)));
}
// ELF 0818A2A9..0818A326: first element of each copied matrix row goes through x87.
inline Mat4 exitTransform(const Mat4& source)
{Mat4 result=source;for(unsigned i=0;i<16;i+=4)result.m[i]=store(wideQuiet(result.m[i]));return result;}
// ELF 08189304..08189338: both facing comparisons are quiet and ordered.
inline bool refusesFacing(Real facing,bool front)
{return (greater(wide(.5f),facing)&&front)||(greater(facing,wide(-.5f))&&!front);}
}}}}
#endif
