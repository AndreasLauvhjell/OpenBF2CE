// [INFERRED] Placement for the dedicated ELF's traversal expressions.
#pragma once
#include "../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate instead of 30
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace traversal_arithmetic {
using namespace bf2x87;
inline Real clampState(Real value)
{
    if (greater(wide(0),value)) return wide(0);
    return greater(value,wide(1)) ? wide(1) : value;
}
// ELF 08188DCA..08188DDD; the sole caller stores at 08246AEE.
inline float ladderState(float y,float bottom,float height)
{ return store(clampState(div(sub(wide(y),wide(bottom)),wide(height)))); }
// ELF 08188E46..08188E4C: the reused argument slot stores only after the addition.
inline float ladderPosition(float bottom,float height,float state)
{ return store(add(mul(wide(height),wide(state)),wide(bottom))); }
// ELF 0817DAF4..0817DB0A: compare the live quotient, then keep its binary32 store.
inline float segmentStep(float speed,float length)
{
    const Real value=div(wide(speed),mul(wide(100),wide(length)));
    const float saved=store(value);
    return greater(value,wide(1)) ? 1.0f : saved;
}
inline Real root(Real squared)
{
    const Real value=squareRoot(squared);
    return isNaN(value) ? wide(std::sqrt(store(squared))) : value;
}
// ELF 0818918E..081894F3 / 081D0FD1..081D10D9: save vector fields but
// retain differences for the squared length; only the near-unit difference spills.
inline Vec3 normalisedDifference(const Vec3& a,const Vec3& b,bool zFirst=true,bool spillUnitDifference=true)
{
    const Real x=sub(wide(a.x),wide(b.x)),y=sub(wide(a.y),wide(b.y)),z=sub(wide(a.z),wide(b.z));
    const Vec3 saved{store(x),store(y),store(z)};
    const Real xy=zFirst ? add(mul(y,y),mul(x,x)) : add(mul(x,x),mul(y,y));
    const Real sq=zFirst ? add(mul(z,z),xy) : add(xy,mul(z,z));
    const Real epsilon=wide(0.00000011920929f);
    const Real unitDifference=sub(sq,wide(1));
    if (greater(epsilon,bf2x87::abs(spillUnitDifference ? wide(store(unitDifference)) : unitDifference))) return saved;
    if (greater(epsilon,bf2x87::abs(sq))) return {0,0,0};
    const Real inverse=div(wide(1),root(sq));
    return {store(mul(wide(saved.x),inverse)),store(mul(wide(saved.y),inverse)),store(mul(inverse,wide(saved.z)))};
}
inline Real dot(const Vec3& a,const Vec3& b)
{ return add(add(mul(wide(a.y),wide(b.y)),mul(wide(a.x),wide(b.x))),mul(wide(a.z),wide(b.z))); }
// ELF 081D0B51..081D0BDA: endpoint Y adjustments stay live for the line
// difference. Only start.Y and the line length spill before the position query.
inline float ziplineLength(const Vec3& a,const Vec3& b)
{
    const Real x=sub(wide(b.x),wide(a.x));
    const Real y=sub(sub(wide(b.y),wide(0.07f)),sub(wide(a.y),wide(0.07f)));
    const Real z=sub(wide(b.z),wide(a.z));
    return store(root(add(add(mul(y,y),mul(x,x)),mul(z,z))));
}
// ELF 081D0BED..081D0C33: live numerator, stored denominator, then clamp.
inline float ziplineState(const Vec3& start,const Vec3& position,float length)
{
    const Real x=sub(wide(position.x),wide(start.x));
    const Real y=sub(wide(position.y),wide(start.y));
    const Real z=sub(wide(position.z),wide(start.z));
    return store(clampState(div(root(add(mul(z,z),add(mul(y,y),mul(x,x)))),wide(length))));
}
// ELF 081D0CCE..081D0DC8: distance uses live differences; normalization
// reloads their binary32 stores, then all position products stay live.
inline Vec3 ziplinePosition(const Vec3& a,const Vec3& b,float state)
{
    const Real x=sub(wide(b.x),wide(a.x));
    const Real y=sub(sub(wide(b.y),wide(0.07f)),sub(wide(a.y),wide(0.07f)));
    const Real z=sub(wide(b.z),wide(a.z));
    const Vec3 start{a.x,store(sub(wide(a.y),wide(0.07f))),a.z};
    Vec3 direction{store(x),store(y),store(z)};
    const float distance=store(mul(root(add(add(mul(y,y),mul(x,x)),mul(z,z))),wide(state)));
    const Real dx=wide(direction.x),dy=wide(direction.y),dz=wide(direction.z);
    const Real sq=add(add(mul(dy,dy),mul(dx,dx)),mul(dz,dz));
    const Real epsilon=wide(0.00000011920929f);
    if (!greater(epsilon,bf2x87::abs(wide(store(sub(sq,wide(1))))))) {
        if (greater(epsilon,bf2x87::abs(sq))) direction={0,0,0};
        else {
            const Real inverse=div(wide(1),root(sq));
            direction={store(mul(dx,inverse)),store(mul(dy,inverse)),store(mul(inverse,dz))};
        }
    }
    return {store(add(mul(wide(direction.x),wide(distance)),wide(start.x))),
            store(add(mul(wide(direction.y),wide(distance)),wide(start.y))),
            store(add(mul(wide(direction.z),wide(distance)),wide(start.z)))};
}
// ELF 081CBC2C..081CBC5D: differences are not narrowed before scaling.
inline Vec3 rotationalSpeed(const Vec3& current,const Vec3& previous)
{
    return {store(mul(sub(wide(current.x),wide(previous.x)),wide(tickrate::tickSeconds()))),
            store(mul(sub(wide(current.y),wide(previous.y)),wide(tickrate::tickSeconds()))),
            store(mul(sub(wide(current.z),wide(previous.z)),wide(tickrate::tickSeconds())))};
}
} } } }
#endif
