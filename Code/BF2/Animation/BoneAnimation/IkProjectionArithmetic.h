// [INFERRED] Private placement of dedicated skeleton IK expressions.
#pragma once
#include "../../Platform/X87Compat.h"
#include "../../Math/Mat4.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace anim { namespace ik_projection_arithmetic {
using namespace bf2x87;
using hfe::Vec3;
using hfe::Mat4;
// ELF 0834C2F5..0834C36A / 0834C3C5..0834C44C: the handle unit test
// stays live; the effector test stores its signed difference before FABS.
inline Vec3 normalized(const Vec3& start,const Vec3& target,bool effector,Real& length)
{
    const Real x=sub(wide(start.x),wide(target.x)),y=sub(wide(start.y),wide(target.y)),z=sub(wide(start.z),wide(target.z));
    const Vec3 saved{store(x),store(y),store(z)};
    const Real xy=add(mul(y,y),mul(x,x));
    const Real square=effector?add(mul(z,z),xy):add(xy,mul(z,z));
    Real difference=sub(square,wide(1));if(effector)difference=wide(store(difference));
    if(quietGreater(wide(FLT_EPSILON),bf2x87::abs(difference)))return saved;
    if(quietGreater(wide(FLT_EPSILON),bf2x87::abs(square)))return {0,0,0};
    Real denominator=squareRoot(square);
    if(isNaN(denominator))
    {
        // ELF 0834CB96 / 0834CC00: materialize the retained segment
        // length only when the normalization calls the float library fallback.
        length=wide(store(length));
        denominator=wide(std::sqrt(store(square))); // ELF SQRTF 0834CB9F / 0834CC11
    }
    const Real inverse=div(wide(1),denominator);
    return {store(mul(wide(saved.x),inverse)),store(mul(wide(saved.y),inverse)),store(mul(inverse,wide(saved.z)))};
}
struct Projection {Vec3 handle,effector;};
// ELF 0834C288..0834C48C: the segment root remains live through both
// projections unless an exceptional normalization explicitly spills it.
inline Projection project(const Vec3& start,const Vec3& middle,const Vec3& end,
                          const Vec3& handle,const Vec3& effector)
{
    const Real x=sub(wide(end.x),wide(middle.x)),y=sub(wide(end.y),wide(middle.y)),z=sub(wide(end.z),wide(middle.z));
    store(x);store(y);store(z);
    Real length=rootFloat(add(add(mul(y,y),mul(x,x)),mul(z,z))); // ELF SQRTF 0834CC49
    const Vec3 a=normalized(start,handle,false,length);
    const Real ax=mul(wide(a.x),length),ay=mul(wide(a.y),length),az=mul(wide(a.z),length);
    store(ax);store(ay);store(az);
    const Vec3 projectedHandle{store(add(wide(handle.x),ax)),store(add(ay,wide(handle.y))),store(add(az,wide(handle.z)))};
    const Vec3 b=normalized(start,effector,true,length);
    const Real bx=mul(wide(b.x),length),by=mul(wide(b.y),length),bz=mul(length,wide(b.z));
    store(bx);store(by);store(bz);
    const Vec3 projectedEffector{store(add(wide(effector.x),bx)),store(add(wide(effector.y),by)),store(add(wide(effector.z),bz))};
    return {projectedHandle,projectedEffector};
}
// ELF 0834C564..0834C5A3 and the repeated joint/handle copies: row one
// through row three quiet their first lane; row zero is copied as raw bits.
inline Mat4 matrixCopy(const Mat4& input)
{
    Mat4 result=input;result.m[4]=store(wideQuiet(input.m[4]));result.m[8]=store(wideQuiet(input.m[8]));result.m[12]=store(wideQuiet(input.m[12]));return result;
}
// ELF 0834C752..0834C7C7 / 0834CA09..0834CA8C: the two local
// translations use identical live associations through the final float stores.
inline void translation(Mat4& output,const Mat4& local,const Mat4& parent)
{
    const Real x=wide(local.m[12]),y=wide(local.m[13]),z=wide(local.m[14]);
    const Real px=add(add(add(mul(wide(parent.m[4]),y),mul(wide(parent.m[0]),x)),mul(wide(parent.m[8]),z)),wide(parent.m[12]));
    const Real py=add(add(mul(wide(parent.m[9]),z),add(mul(wide(parent.m[5]),y),mul(wide(parent.m[1]),x))),wide(parent.m[13]));
    const Real pz=add(add(mul(z,wide(parent.m[10])),add(mul(y,wide(parent.m[6])),mul(x,wide(parent.m[2])))),wide(parent.m[14]));
    output.m[12]=store(px);output.m[13]=store(py);output.m[14]=store(pz);
}
}}}
#endif
