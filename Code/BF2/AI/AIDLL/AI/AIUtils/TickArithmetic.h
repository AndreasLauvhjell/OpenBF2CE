// Selective stores in the dedicated vehicle and plan-entry expressions.
#ifndef BF2_AI_TICKARITHMETIC_H
#define BF2_AI_TICKARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace tick_arithmetic {
using bf2x87::wide;
using R = bf2x87::Real;

// ELF 002AA1C6..002AA232 / 002AA8A2..002AA908: both tests consume the live sum.
inline void normal2(Vec2& value)
{
    const R sum=wide(value.y)*wide(value.y)+wide(value.x)*wide(value.x);
    if (wide(1.1920929e-07f)>bf2x87::abs(sum-wide(1))) return;
    if (wide(1.4210855e-14f)>bf2x87::abs(sum)) {
        value.x=value.y=0;
        return;
    }
    const R inverse=wide(1)/bf2x87::rootFloat(sum);
    value.x=bf2x87::store(wide(value.x)*inverse);
    value.y=bf2x87::store(wide(value.y)*inverse);
}

// ELF 002AA102..002AA170: each accumulating yaw operation spills to binary32.
inline float boatYaw(const Vec3& axis,const Vec3& rotation)
{
    const float x=bf2x87::store(wide(axis.x)*wide(rotation.x));
    const float xy=bf2x87::store(wide(axis.y)*wide(rotation.y)+wide(x));
    return bf2x87::store(wide(axis.z)*wide(rotation.z)+wide(xy));
}

// ELF 002AA28A..002AA2E5: the first turn product spills; alignment and turn compare live.
inline float boatPivot(const Vec2& normal,const Vec2& facing,const Vec2& direction,float& alignment)
{
    const float x=bf2x87::store(wide(normal.x)*wide(direction.x));
    R turn=wide(normal.y)*wide(direction.y)+wide(x);
    const R dot=wide(facing.y)*wide(direction.y)+wide(facing.x)*wide(direction.x);
    alignment=bf2x87::store(dot);
    if (wide(0)>=dot) turn=turn>wide(0) ? wide(1) : wide(0)>turn ? wide(-1) : wide(0);
    return bf2x87::store(turn);
}

// ELF 002AA311..002AA33A: the forward-speed dot remains live through the brake tests.
inline R forward(const Vec3& velocity,const Vec3& axis)
{
    return (wide(velocity.y)*wide(axis.y)+wide(velocity.x)*wide(axis.x))
        +wide(velocity.z)*wide(axis.z);
}

inline R clamp(R value)
{
    if (wide(-1)>value) return wide(-1);
    return value>wide(1) ? wide(1) : value;
}
inline float sign(R value)
{ return value>wide(0) ? 1 : wide(0)>value ? -1 : 0; }

// ELF 002AA46D..002AA481 / 002AA847..002AA84F / 002AADBC..002AADCA.
inline float logArgument(R magnitude)
{ return bf2x87::store(magnitude*wide(9)+wide(1)); }

// ELF 002AA7B3..002AA7F5: sinf's ST0 answer is not stored before the yaw subtraction.
inline R boatTurn(R sine,float yaw)
{ return clamp(sine-clamp(wide(yaw))*wide(.1f)); }

// ELF 002ABA6F..002ABAF0: the unit test is live; the zero test reads the float copy.
inline void carNormal(Vec2& value)
{
    const R sum=wide(value.y)*wide(value.y)+wide(value.x)*wide(value.x);
    if (wide(1.1920929e-07f)>bf2x87::abs(sum-wide(1))) return;
    if (1.4210855e-14f>std::fabs(bf2x87::store(sum))) {
        value.x=value.y=0;
        return;
    }
    const R inverse=wide(1)/bf2x87::rootFloat(sum);
    value.x=bf2x87::store(wide(value.x)*inverse);
    value.y=bf2x87::store(inverse*wide(value.y));
}

// ELF 002ABED2..002ABF70 / 002AC008..002AC09A: component stores do not pop.
// The second diagonal tests a stored sum for zero; the first tests it live.
inline Vec3 diagonal(const Vec3& forward,const Vec3& right,float length,float width,bool add)
{
    const R px=wide(length)*wide(forward.x),py=wide(forward.y)*wide(length),
            pz=wide(length)*wide(forward.z);
    const R rx=wide(right.x)*wide(width),ry=wide(right.y)*wide(width),rz=wide(right.z)*wide(width);
    const R x=add ? px+rx : px-rx,y=add ? py+ry : py-ry,z=add ? pz+rz : pz-rz;
    Vec3 result={bf2x87::store(x),bf2x87::store(y),bf2x87::store(z)};
    const R sum=z*z+(y*y+x*x);
    if (wide(1.1920929e-07f)>bf2x87::abs(wide(1)-sum)) return result;
    if (add ? 1.1920929e-07f>std::fabs(bf2x87::store(sum))
            : wide(1.1920929e-07f)>bf2x87::abs(sum)) return {0,0,0};
    const R inverse=wide(1)/bf2x87::rootFloat(sum);
    result.x=bf2x87::store(wide(result.x)*inverse);
    result.y=bf2x87::store(wide(result.y)*inverse);
    result.z=bf2x87::store(inverse*wide(result.z));
    return result;
}

// ELF 002AC0A0..002AC12A and the seven sibling trace-target expansions.
inline Vec3 traceTarget(const Vec3& origin,const Vec3& axis,float length,bool back)
{
    const R x=wide(length)*wide(axis.x),y=wide(length)*wide(axis.y),z=wide(length)*wide(axis.z);
    return {bf2x87::store(back ? wide(origin.x)-x : x+wide(origin.x)),
            bf2x87::store(back ? wide(origin.y)-y : y+wide(origin.y)),
            bf2x87::store(back ? wide(origin.z)-z : z+wide(origin.z))};
}

// ELF 002AC24B..002AC2B0 and sibling trace-distance expansions: differences and root live.
inline R squared3(const Vec3& a,const Vec3& b)
{
    const R x=wide(a.x)-wide(b.x),y=wide(a.y)-wide(b.y),z=wide(a.z)-wide(b.z);
    return z*z+(y*y+x*x);
}
inline R distance3(const Vec3& a,const Vec3& b)
{ return bf2x87::rootFloat(squared3(a,b)); }

// ELF 002AE3E1..002AE485 / 002AE529..002AE5CB / 002AE6E4..002AE763.
inline void reverse(float& angle)
{
    const float magnitude=std::fabs(angle);
    if (magnitude>1.5707964f)
        angle=bf2x87::store(wide(sign(wide(angle)))*(wide(3.1415927f)-wide(magnitude)));
}

// ELF 002ADBE0..002ADC76 / 002AE8A5..002AE8F4: both ratios spill across getMaxSpeed.
inline float spaceSpeed(float ratio,float maximum)
{ return bf2x87::store(wide(maximum)-(wide(1)-wide(ratio))*(wide(maximum)-wide(2))); }

// ELF 002AFC26..002AFC73 / 002AFC78..002AFD01: neither projected point nor miss spills.
inline R projectionMiss(const Vec2& axis,R along,float distance,const Vec2& origin,const Vec2& target)
{
    const R x=(wide(axis.x)*along)*wide(distance)+wide(origin.x)-wide(target.x);
    const R y=(along*wide(axis.y))*wide(distance)+wide(origin.y)-wide(target.y);
    return y*y+x*x;
}
inline R dot2(const Vec2& a,const Vec2& b)
{ return wide(a.y)*wide(b.y)+wide(a.x)*wide(b.x); }

// ELF 002B57C3..002B5886 / 002B6141..002B6204 and the successful fallback arms.
inline void normal3(Vec3& value)
{
    const R sum=(wide(value.y)*wide(value.y)+wide(value.x)*wide(value.x))+wide(value.z)*wide(value.z);
    if (wide(1.1920929e-07f)>bf2x87::abs(sum-wide(1))) return;
    if (1.1920929e-07f>std::fabs(bf2x87::store(sum))) {
        value={0,0,0};
        return;
    }
    const R inverse=wide(1)/bf2x87::rootFloat(sum);
    value.x=bf2x87::store(wide(value.x)*inverse);
    value.y=bf2x87::store(wide(value.y)*inverse);
    value.z=bf2x87::store(inverse*wide(value.z));
}

// ELF 002B59A0..002B59F2: reciprocal and component differences remain live until each store.
inline Vec3 acceleration(const Vec3& speed,const Vec3& previous,float dt)
{
    const R inverse=wide(1)/wide(dt);
    return {bf2x87::store((wide(speed.x)-wide(previous.x))*inverse),
            bf2x87::store((wide(speed.y)-wide(previous.y))*inverse),
            bf2x87::store((wide(speed.z)-wide(previous.z))*inverse)};
}

// ELF 002B5A57..002B5AE5 / 002B5AF3..002B5B64: three dots spill before the next transform.
inline Vec3 transform(const Vec3& v,const float* m)
{
    return {bf2x87::store((wide(m[4])*wide(v.y)+wide(m[0])*wide(v.x))+wide(m[8])*wide(v.z)),
            bf2x87::store((wide(m[5])*wide(v.y)+wide(m[1])*wide(v.x))+wide(m[9])*wide(v.z)),
            bf2x87::store((wide(m[6])*wide(v.y)+wide(m[2])*wide(v.x))+wide(m[10])*wide(v.z))};
}

// ELF 002B5C31..002B5C83: the difference clamps live before the asinf argument store.
inline float pitchArgument(float current,float previous)
{ return bf2x87::store(clamp(wide(current)-wide(previous))); }
inline float pitchRate(R sine,float dt)
{
    R rate=sine/wide(dt);
    if (wide(-.1f)>rate) rate=wide(-.1f);
    else if (rate>wide(.1f)) rate=wide(.1f);
    return bf2x87::store(rate);
}

// ELF 002B8EAD..002B8F96 / 002B5D15..002B5E10: clamp twice, then store only after subtraction.
inline float aimError(const Vec3& direction,const Vec3& axis)
{
    const float argument=bf2x87::store(clamp(clamp(forward(direction,axis))));
    return bf2x87::store(bf2x87::libAcosf(argument)-wide(1.5707964f)); // ELF 002B8F13 / 002B8F7C / 002C05D1 / 002C064F
}

// ELF 002C62CD..002C634C / 002C8228..002C829F: angle clamps and the
// rear-quadrant addition precede its first float store. Only tanks replace
// an exactly zero rear angle with pi.
inline R turnAngle(R acosResult,const Vec2& forward,const Vec2& direction,bool tank)
{
    const R halfPi=wide(1.570796371f);
    R angle=acosResult-halfPi;
    if (-halfPi>angle) angle=-halfPi;
    else if (angle>halfPi) angle=halfPi;
    if (dot2(forward,direction)<wide(0)) {
        if (tank && angle==wide(0)) angle=wide(3.141592741f);
        else {
            const R sign=angle>wide(0) ? wide(1) : wide(0)>angle ? wide(-1) : wide(0);
            angle=angle+sign*halfPi;
        }
    }
    return angle;
}
}}}}
#endif
#endif
