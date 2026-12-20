// Native dedicated rotation-axis state machine.
#pragma once
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rotation_axis_arithmetic {
using namespace bf2x87;
struct Settings {
    float acceleration,deceleration,continuous,maximumSpeed,maximumRotation,minimumRotation;
    bool remember,snap,automatic,useDeceleration,cap;
};
// ELF 081EA58F..081EA5B4 / 081EAA30..081EAA50. The first FSTS is not a reload.
inline Real integrated(float rotation,float speed,float continuous,float dt,bool copyFirst=true)
{
    const Real first=add(mul(wide(speed),wide(dt)),wide(rotation));
    if (copyFirst) (void)store(first);
    return add(first,mul(wide(dt),wide(continuous)));
}
// ELF 081EA8EF..081EA910 / 081EAA06..081EAA26: the increasing old-model
// ramp tests the live sum; all other ramps reload the stored state for clipping.
inline void ramp(float& value,Real target,float rate,float dt,bool increase,bool liveTest)
{
    const Real amount=mul(wide(store(bf2x87::abs(wide(rate)))),wide(dt));
    const Real next=increase ? add(amount,wide(value)) : sub(wide(value),amount);
    value=store(next);
    const Real tested=liveTest ? next : wide(value);
    if (increase ? greater(tested,target) : greater(target,tested)) value=store(target);
}
// ELF 081EA3B0..081EABC9. No floating result crosses a call in this body.
inline void step(const Settings& t,float input,float dt,int oldModel,float capModifier,
                 float& rotation,float& speed,float& excess,bool& settled)
{
    const Real zero=wide(0),one=wide(1);
    if (t.acceleration==0 && t.continuous==0) return;
    Real drive=wide(input);
    if (t.remember && greaterEqual(mul(wide(excess),drive),zero)) {
        const Real total=add(wide(excess),drive);
        excess=store(total);
        if (greater(total,wide(40))) excess=40;
        if (greater(wide(-40),wide(excess))) excess=-40;
        drive=wide(excess);
        if (greater(drive,one)) drive=one;
        else if (greater(wide(-1),drive)) drive=wide(-1);
        excess=store(sub(wide(excess),drive));
    } else excess=0;
    if (t.snap && ((greater(wide(0.05f),drive)&&greater(wide(rotation),zero))
        || (greater(drive,wide(-0.05f))&&greater(zero,wide(rotation))))) rotation=0;
    if (oldModel==1) {
        const float magnitude=t.automatic ? t.maximumRotation : t.maximumSpeed;
        Real target=greater(wide(t.acceleration),zero) ? mul(drive,wide(magnitude)) :
            (greater(zero,wide(t.acceleration)) ? mul(-drive,wide(magnitude)) : zero);
        if (t.cap) {
            const Real cap=mul(wide(t.maximumSpeed),wide(capModifier));
            const Real negativeCap=mul(-wide(t.maximumSpeed),wide(capModifier));
            if (greater(target,cap)) target=cap;
            if (greater(negativeCap,target)) target=negativeCap;
        }
        float& value=t.automatic ? rotation : speed;
        if (greater(target,wide(value))) ramp(value,target,t.acceleration,dt,true,true);
        else if (greater(wide(value),target))
            ramp(value,target,t.useDeceleration?t.deceleration:t.acceleration,dt,false,false);
        if (!t.automatic) rotation=store(integrated(rotation,speed,t.continuous,dt));
        if (t.maximumRotation==0 && t.minimumRotation==0) {
            Real angle=wide(rotation);
            if (greater(angle,wide(180))) { angle=sub(angle,wide(360)); rotation=store(angle); }
            if (greater(wide(-180),angle)) rotation=store(add(angle,wide(360)));
            settled=false;
            return;
        }
        if (greater(wide(rotation),wide(t.maximumRotation))) { rotation=t.maximumRotation; return; }
        if (greater(wide(t.minimumRotation),wide(rotation))) { rotation=t.minimumRotation; return; }
        settled=false;
        return;
    }
    const Real epsilon=wide(0.00000011920929f);
    bool synthesised=false;
    if (t.automatic && greaterEqual(epsilon,bf2x87::abs(drive))
        && !greaterEqual(epsilon,bf2x87::abs(wide(rotation)))) {
        drive=greater(wide(rotation),zero) ? wide(-1) : one;
        synthesised=true;
    }
    const Real target=greater(wide(t.acceleration),zero) ? mul(drive,wide(t.maximumSpeed)) :
        (greater(zero,wide(t.acceleration)) ? mul(-drive,wide(t.maximumSpeed)) : zero);
    if (greaterEqual(target,zero)) {
        if (greater(target,wide(speed))) {
            const bool use=t.useDeceleration&&greater(zero,wide(rotation));
            ramp(speed,target,use?t.deceleration:t.acceleration,dt,true,false);
        } else if (greater(wide(speed),target))
            ramp(speed,target,t.useDeceleration?t.deceleration:t.acceleration,dt,false,false);
    } else {
        if (greater(wide(speed),target)) {
            const bool use=t.useDeceleration&&greater(wide(rotation),zero);
            ramp(speed,target,use?t.deceleration:t.acceleration,dt,false,false);
        } else if (greater(target,wide(speed)))
            ramp(speed,target,t.useDeceleration?t.deceleration:t.acceleration,dt,true,false);
    }
    Real angle=integrated(rotation,speed,t.continuous,dt,!(t.automatic&&synthesised));
    if (t.automatic&&synthesised && (greater(angle,zero)!=greaterEqual(wide(rotation),zero))) {
        speed=0; angle=zero;
    }
    rotation=store(angle);
    if (!greaterEqual(epsilon,bf2x87::abs(wide(t.maximumRotation)))) {
        if (greater(wide(rotation),wide(t.maximumRotation))) rotation=t.maximumRotation;
        else settled=false;
    }
    if (!greaterEqual(epsilon,bf2x87::abs(wide(store(sub(wide(t.minimumRotation),zero)))))) {
        if (greater(wide(t.minimumRotation),wide(rotation))) rotation=t.minimumRotation;
        else settled=false;
        return;
    }
    angle=wide(rotation);
    if (greater(angle,wide(180))) rotation=store(sub(angle,wide(360)));
    else if (greater(wide(-180),angle)) rotation=store(add(angle,wide(360)));
    settled=false;
}
} } } }
#endif
