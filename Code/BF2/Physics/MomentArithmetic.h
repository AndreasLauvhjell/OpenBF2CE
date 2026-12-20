// [INFERRED] Shared placement for rigid-body ELF moment expressions.
#pragma once
#include "DragArithmetic.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace moment_arithmetic {
using namespace drag_arithmetic;
inline Vector load(const Vec3& v) { return {wide(v.x),wide(v.y),wide(v.z)}; }
inline Vector difference(const Vec3& a,const Vec3& b)
{ return {sub(wide(a.x),wide(b.x)),sub(wide(a.y),wide(b.y)),sub(wide(a.z),wide(b.z))}; }
inline Real squaredXYZ(const Vector& v)
{ return add(add(mul(v.x,v.x),mul(v.y,v.y)),mul(v.z,v.z)); }
inline Vec3 stored(const Vector& v) { return {store(v.x),store(v.y),store(v.z)}; }
// ELF 081A519B..081A51EA: no store between segment difference and midpoint sum.
inline Vec3 ropeMidpoint(const Vec3& start,const Vec3& end)
{
    const Vector d=difference(end,start);
    stored(d); // FSTS copies raise binary32 exceptions without narrowing the live differences.
    const Vector half{mul(d.x,wide(0.5f)),mul(d.y,wide(0.5f)),mul(d.z,wide(0.5f))};
    stored(half);
    return {store(add(half.x,wide(start.x))),store(add(half.y,wide(start.y))),
        store(add(half.z,wide(start.z)))};
}
// ELF 082ACAD5..082ACAEA: the saved timer and live quotient have different widths.
inline float rotorCoast(float& timer,float dt,float speed)
{
    const Real remaining=sub(wide(timer),wide(dt));
    timer=store(remaining);
    return store(mul(div(remaining,wide(3)),wide(speed)));
}
// ELF 082ACB4D..082ACB58: only the final accumulated rotation spills.
inline float rotorStep(float angle,float modifier,float rate,float frameScale)
{ return store(add(mul(mul(wide(modifier),wide(rate)),wide(frameScale)),wide(angle))); }
// ELF 082AB40B..082AB47D: matrix products are not narrowed before the final differences.
inline Vec3 springRest(const float* m,const Vec3& deflection,const Vec3& relation)
{
    Vec3 result;
    float* out=&result.x;
    const float* r=&relation.x;
    for (int i=0;i<3;++i) {
        const Real d=add(add(mul(wide(m[i]),wide(deflection.x)),mul(wide(m[4+i]),wide(deflection.y))),
            mul(wide(m[8+i]),wide(deflection.z)));
        out[i]=store(sub(wide(r[i]),d));
    }
    return result;
}
// ELF 082AB03F..082AB06F/082AB260..082AB284; unordered takes the first wrap.
inline float wheelAngle(float angle,float step,float dt)
{
    const Real next=add(mul(wide(dt),wide(step)),wide(angle));
    if (!greater(next,wide(-3.1415927f))) return store(add(next,wide(6.2831855f)));
    if (!less(next,wide(3.1415927f))) return store(sub(next,wide(6.2831855f)));
    return store(next);
}
// ELF 0835E32C..0835E356, 0835EAAC..0835EAE6: products and differences stay live.
inline Vector cross(const Vector& a,const Vec3& b)
{
    return {sub(mul(a.y,wide(b.z)),mul(a.z,wide(b.y))),
        sub(mul(a.z,wide(b.x)),mul(a.x,wide(b.z))),
        sub(mul(a.x,wide(b.y)),mul(a.y,wide(b.x)))};
}
// ELF 0835EAF6..0835EB5C and 08360FCA..08361030: X compares live, Y/Z reload.
inline void addMoment(Vec3& value,const Vector& moment,bool liveX)
{
    const Real x=add(moment.x,wide(value.x));
    value.x=store(x);
    value.y=store(add(moment.y,wide(value.y)));
    value.z=store(add(moment.z,wide(value.z)));
    if (less(bf2x87::abs(liveX ? x : wide(value.x)),wide(0.000001f))) value.x=0;
    if (less(bf2x87::abs(wide(value.y)),wide(0.000001f))) value.y=0;
    if (less(bf2x87::abs(wide(value.z)),wide(0.000001f))) value.z=0;
}
// ELF 08360CDF..08360D2F: X squared spills; Y/Z squared stay live.
inline Vec3 inverseInertia(float x,float y,float z)
{
    const Real xx=wide(store(mul(wide(x),wide(x))));
    const Real yy=mul(wide(y),wide(y)),zz=mul(wide(z),wide(z));
    return {store(div(wide(3),add(zz,yy))),store(div(wide(3),add(zz,xx))),
        store(div(wide(3),add(xx,yy)))};
}
inline int increment(int count)
{
    const std::uint32_t bits=static_cast<std::uint32_t>(count)+1u;
    int result; std::memcpy(&result,&bits,sizeof(result)); return result;
}
// ELF 08365410..08365467; unordered comparisons take the same JBE arms as the image.
inline float adjusted(float current,float value)
{
    if (current==0.0f) return value;
    if (greater(wide(current),wide(0))) {
        if (greater(wide(value),wide(0)))
            return greater(wide(current),wide(value)) ? current : value;
    } else if (less(wide(value),wide(0))) {
        return greater(wide(current),wide(value)) ? value : current;
    }
    return store(add(wide(value),wide(current)));
}
// ELF 08365360..08365405; X tests its float copy; Y/Z test their live quotients.
inline Vec3 adjustmentMean(const Vec3& previous,const Vec3& value,int count)
{
    const Real n=wide(static_cast<float>(count)),next=wide(static_cast<float>(increment(count)));
    const Real x=div(add(mul(wide(previous.x),n),wide(value.x)),next);
    const Real y=div(add(mul(wide(previous.y),n),wide(value.y)),next);
    const Real z=div(add(mul(n,wide(previous.z)),wide(value.z)),next);
    return {less(bf2x87::abs(wide(store(x))),wide(0.000001f)) ? 0.0f : store(x),
        less(bf2x87::abs(y),wide(0.000001f)) ? 0.0f : store(y),
        less(bf2x87::abs(z),wide(0.000001f)) ? 0.0f : store(z)};
}
// ELF 0835E48F..0835E549 and 0835E5E1..0835E687; CVTSI2SS before x87 arithmetic.
inline Vec3 mean(const Vec3& previous,const Vector& value,int count)
{
    const Real n=wide(static_cast<float>(count));
    const Real inverse=div(wide(1),wide(static_cast<float>(increment(count))));
    return {store(mul(add(mul(wide(previous.x),n),value.x),inverse)),
        store(mul(add(mul(wide(previous.y),n),value.y),inverse)),
        store(mul(inverse,add(mul(wide(previous.z),n),value.z)))};
}
// ELF 083A9830..083A99EF: live length, inverse and along; stored direction/offset for the dot.
inline Real closestDistance(const Vec3& point,const Vec3* start,const Vec3* end)
{
    const Vector delta=difference(*end,*start);
    const Vec3 direction=stored(delta),offset=stored(difference(point,*start));
    const Real length=root(squaredXYZ(delta));
    const Real inverse=div(wide(1),length);
    const Real along=mul(add(add(mul(wide(direction.y),wide(offset.y)),
        mul(wide(direction.x),wide(offset.x))),mul(wide(direction.z),wide(offset.z))),inverse);
    if (less(along,wide(0))) return root(squaredXYZ(load(offset)));
    if (greater(along,length)) return root(squaredXYZ(difference(point,*end)));
    const Vector distance{
        sub(wide(point.x),add(mul(mul(wide(direction.x),along),inverse),wide(start->x))),
        sub(wide(point.y),add(mul(mul(wide(direction.y),along),inverse),wide(start->y))),
        sub(wide(point.z),add(mul(mul(wide(direction.z),along),inverse),wide(start->z)))};
    return root(squaredXYZ(distance));
}
} } } }
#endif
