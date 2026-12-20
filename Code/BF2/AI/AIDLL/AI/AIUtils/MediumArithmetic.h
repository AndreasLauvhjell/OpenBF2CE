// Selective stores in the dedicated medium-detail movement entries.
#ifndef BF2_AI_MEDIUMARITHMETIC_H
#define BF2_AI_MEDIUMARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "TickArithmetic.h"
namespace dice { namespace hfe { namespace ai { namespace medium_arithmetic {
using bf2x87::wide;
using R=bf2x87::Real;

// ELF 002BA71D..002BA78A and the five sibling point-distance expansions.
inline float delta(const Vec2& point,const Vec2& position,Vec2& result)
{
    const R x=wide(point.x)-wide(position.x),y=wide(point.y)-wide(position.y);
    result={bf2x87::store(x),bf2x87::store(y)};
    return bf2x87::store(bf2x87::rootFloat(x*x+y*y));
}

// ELF 002BA874..002BA974: target components stay live; dot spills across acosf.
// The angle's sign is tested live, but the reverse correction reloads its float copy.
inline float heading(const Vec2& delta,float distance,const Vec2& forward,float& dot,
                     bool storedDotProduct=false,bool storedAngleSign=false)
{
    const R inverse=wide(1)/wide(distance);
    const R x=inverse*wide(delta.x),z=inverse*wide(delta.y);
    const R right=z*(-wide(forward.x))+x*wide(forward.y);
    const R first=wide(forward.x)*x;
    dot=bf2x87::store(wide(forward.y)*z+(storedDotProduct ? wide(bf2x87::store(first)) : first));
    const float argument=bf2x87::store(tick_arithmetic::clamp(tick_arithmetic::clamp(right)));
    const R angle=bf2x87::libAcosf(argument)-wide(1.5707964f); // ELF 002BA929 / 002BB857 / 002BD7AC / 002BE5AD
    const float stored=bf2x87::store(angle);
    const R signInput=storedAngleSign ? wide(stored) : angle;
    return dot<0 ? bf2x87::store(wide(tick_arithmetic::sign(signInput))*wide(3.1415927f)-wide(stored)) : stored;
}

// ELF 002BA974..002BA98F: clamp and both scale operations precede the float store.
inline float scaledSpeed(float dot,float up,float scale)
{
    const R factor=wide(.2f)>wide(dot) ? wide(.2f) : wide(dot);
    return bf2x87::store((factor*wide(up))*wide(scale));
}

// ELF 002BA9E7..002BAA19: radius and angular-step clamps compare live.
inline R limit(float step,float radius)
{
    const R bounded=wide(1)>wide(radius) ? wide(1) : wide(radius);
    const R angle=wide(step)/bounded;
    return wide(.003926991f)>angle ? wide(.003926991f) : angle;
}

// ELF 002BB027..002BB092: normalize stored components, then keep the two step products live.
inline void advance(Vec3& position,Vec2 direction,float distance,float dt,float speed)
{
    if (distance>1e-05f) {
        const R inverse=wide(1)/wide(distance);
        direction.x=bf2x87::store(wide(direction.x)*inverse);
        direction.y=bf2x87::store(inverse*wide(direction.y));
    }
    position.x=bf2x87::store((wide(direction.x)*wide(dt))*wide(speed)+wide(position.x));
    position.z=bf2x87::store((wide(dt)*wide(direction.y))*wide(speed)+wide(position.z));
}

// ELF 002BF44B..002BF4E5 / 002BFA2F..002BFA55: component stores do not pop.
inline void followSoldier(Vec3& position,Vec3& forward,const Vec3& origin,
                          const Vec2& delta,float distance,double time,float speed)
{
    const R x=wide(delta.x)/wide(distance),z=wide(delta.y)/wide(distance);
    forward={bf2x87::store(x),0,bf2x87::store(z)};
    position.y=origin.y;
    if (!(wide(time)*wide(speed)>wide(distance))) {
        const float dt=bf2x87::store(wide(time));
        position.x=bf2x87::store(wide(origin.x)+(x*wide(dt))*wide(speed));
        position.z=bf2x87::store(wide(origin.z)+(wide(dt)*z)*wide(speed));
    } else {
        position.x=bf2x87::store(wide(origin.x)+wide(delta.x));
        position.z=bf2x87::store(wide(origin.z)+wide(delta.y));
    }
}

// ELF 002BAC22..002BAD02 / 002BAD02..002BADC7: cross products are stored without popping.
inline Vec3 cross(const Vec3& a,const Vec3& b)
{
    return {bf2x87::store(wide(a.y)*wide(b.z)-wide(a.z)*wide(b.y)),
            bf2x87::store(wide(a.z)*wide(b.x)-wide(a.x)*wide(b.z)),
            bf2x87::store(wide(a.x)*wide(b.y)-wide(a.y)*wide(b.x))};
}
inline Vec3 crossNormal(const Vec3& a,const Vec3& b,bool storedZero,
                        unsigned storedSquares=0,bool storedUnit=false,bool storedProducts=false)
{
    // ELF 002BCAD8 / 002BCB06: the lying-pose lane spills these two products.
    const R firstX=wide(a.y)*wide(b.z), firstY=wide(a.z)*wide(b.x);
    const R x=(storedProducts ? wide(bf2x87::store(firstX)) : firstX)-wide(a.z)*wide(b.y),
            y=(storedProducts ? wide(bf2x87::store(firstY)) : firstY)-wide(a.x)*wide(b.z),
            z=wide(a.x)*wide(b.y)-wide(a.y)*wide(b.x);
    Vec3 result={bf2x87::store(x),bf2x87::store(y),bf2x87::store(z)};
    const R sx=storedSquares&1 ? wide(result.x) : x,
            sy=storedSquares&2 ? wide(result.y) : y,
            sz=storedSquares&4 ? wide(result.z) : z;
    const R sum=(sy*sy+sx*sx)+sz*sz;
    if (storedUnit ? 1.1920929e-07f>std::fabs(bf2x87::store(sum-wide(1)))
                   : wide(1.1920929e-07f)>bf2x87::abs(sum-wide(1))) return result;
    if (storedZero ? 1.1920929e-07f>std::fabs(bf2x87::store(sum))
                   : wide(1.1920929e-07f)>bf2x87::abs(sum)) return {0,0,0};
    const R inverse=wide(1)/bf2x87::rootFloat(sum);
    result.x=bf2x87::store(wide(result.x)*inverse);
    result.y=bf2x87::store(wide(result.y)*inverse);
    result.z=bf2x87::store(inverse*wide(result.z));
    return result;
}
}}}}
#endif
#endif
