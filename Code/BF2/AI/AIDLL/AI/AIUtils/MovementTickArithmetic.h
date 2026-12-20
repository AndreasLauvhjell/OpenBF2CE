// Selective stores in the aerial and obstacle movement controls.
// [INFERRED] Helper names and grouping; instruction ranges accompany each expression.
#ifndef BF2_AI_MOVEMENTTICKARITHMETIC_H
#define BF2_AI_MOVEMENTTICKARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Platform/X87Compat.h"
#include "../../../../Math/Vec3.h"
namespace dice { namespace hfe { namespace ai { namespace movement_tick_arithmetic {
using bf2x87::wide;
using bf2x87::store;
using R=bf2x87::Real;

struct HeliPitchTuning {
    float maximumSpeed,altitudeWeight,speedDifference,maximumAcceleration;
    float accelerationDifference,pitchDifference,maximumInput;
};

// ELF 002C9C5A..002C9DAC: every feedback stage stays live until the input store.
inline float heliPitch(float distance,R altitudeFactor,float speed,float acceleration,
                       float forwardY,float rotation,const HeliPitchTuning& tuning)
{
    const auto clamp=[](R value,float low,float high) {
        return wide(low)>value ? wide(low) : value>wide(high) ? wide(high) : value;
    };
    const R quotient=wide(distance)/wide(50);
    const R distanceFactor=quotient<wide(1) ? quotient : wide(1);
    const R desiredSpeed=distanceFactor*((wide(1)-altitudeFactor*wide(tuning.altitudeWeight))*wide(tuning.maximumSpeed));
    const R speedFactor=clamp((desiredSpeed-wide(speed))/wide(tuning.speedDifference),-1,1);
    const R accelerationFactor=clamp((speedFactor*wide(tuning.maximumAcceleration)-wide(acceleration))/wide(tuning.accelerationDifference),-.1f,1);
    const R pitch=clamp(accelerationFactor*-wide(.4f)-wide(forwardY),-1,1);
    const R pitchFactor=clamp(pitch/wide(tuning.pitchDifference),-1,1);
    const R damping=clamp(wide(4)*wide(rotation),-1.2f,1.2f);
    // ELF 002C9D4F/002C9D59 negates the tuning input, then multiplies.
    // Keep the multiplier loaded even when inlining exposes maximumInput==1:
    // folding that FMUL to FCHS would change a propagated NaN's sign.
    volatile float negativeMaximumInput=-tuning.maximumInput;
    return store(clamp(pitchFactor*wide(negativeMaximumInput)-damping,-tuning.maximumInput,tuning.maximumInput));
}

// ELF 002CE374..002CE3B1: the ground, floor and raised height remain live.
inline float raisedHeight(float targetY,float ground,float clearance,float currentY,float distanceSquared)
{
    const R groundHeight=wide(ground)+wide(clearance);
    const R floor=groundHeight>wide(currentY) ? groundHeight : wide(currentY);
    const R raised=((wide(targetY)-floor)*wide(distanceSquared))*wide(.0001f)+floor;
    return raised>wide(targetY) ? store(raised) : targetY;
}

// ELF 002D3610..002D3657: front's numerator stores before the shared live denominator.
inline float frontRatio(float front,float radius,float length)
{ return store(wide(store(wide(front)-wide(radius)))/(wide(length)-wide(radius))); }

// ELF 002D36C5..002D36FD / 002D4360..002D4384: retain the getter's live half maximum.
inline float tankSpeed(float ratio,R maximum)
{
    const float saved=store(maximum);
    return store(wide(saved)-(wide(1)-wide(ratio))*(wide(saved)-maximum*wide(.5f)));
}

// ELF 002CC1C7..002CC314: live projection, selective component copies and ordered rejects.
inline bool obstacleProjection(const Vec2& position,const Vec2& origin,const Vec2& direction,
                               const Vec2& normal,float radius,float best,R& along)
{
    const R x=wide(position.x)-wide(origin.x),y=wide(position.y)-wide(origin.y);
    const float savedX=store(x),savedY=store(y);
    const R square=x*x+y*y,reach=wide(radius)+wide(1);
    along=x*wide(direction.x)+y*wide(direction.y);
    if (square>reach*reach) return false;
    if (bf2x87::isNaN(square)) along=wide(store(along));
    if (wide(.1f)>along/bf2x87::rootFloat(square)) return false;
    const float side=store(wide(savedX)*wide(normal.x)+wide(savedY)*wide(normal.y));
    return reach>wide(std::fabs(side)) && wide(best)>along;
}

// ELF 002CC8C2..002CC9E0: back distance and offset remain live; products store before addition.
inline void obstacleOffset(const Vec2& closest,const Vec2& origin,const Vec2& normal,float radius,
                           float front,R back,Vec2& position,float& offset)
{
    const R side=(wide(closest.y)-wide(origin.y))*wide(normal.y)+
                 (wide(closest.x)-wide(origin.x))*wide(normal.x);
    const bool goBack=!(side>wide(0))
        ? !(wide(front)>wide(radius)+wide(1) || wide(front)>back)
        : back>wide(radius)+wide(1) || back>wide(front);
    const R room=goBack ? back : wide(front);
    const R distance=wide(radius)>room ? room : wide(radius);
    const R signedDistance=goBack ? -distance : distance;
    const float x=store(wide(normal.x)*signedDistance),y=store(signedDistance*wide(normal.y));
    position={store(wide(x)+wide(closest.x)),store(wide(y)+wide(closest.y))};
    offset=store(distance);
}
}}}}
#endif
#endif
