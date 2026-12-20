// [INFERRED] Shared placement for the ELF engine control expressions.
#pragma once
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace engine_arithmetic {
using namespace bf2x87;
// ELF 082A0CA0..082A0CDC uses FLDL for both brake thresholds.
inline bool braking(float throttle,float input)
{ return (less(wide(throttle),wide(-0.1)) && input>0) || (greater(wide(throttle),wide(0.1)) && input<0); }
// ELF 0829FF9F..0829FFF9. The doubled dt spills, its quotient does not.
inline Real clutchStep(float& dt,float duration)
{
    const Real doubled=add(wide(dt),wide(dt));
    dt=store(doubled);
    return div(doubled,wide(duration));
}
// ELF 082A244E..082A24C3: the quadratic term spills; its input and dot do not.
inline Real propellerScalar(float input,float density,Real projection,float noEffectAt)
{
    const Real relative=sub(wide(input),div(mul(wide(density),projection),wide(noEffectAt)));
    const float quadratic=store(mul(bf2x87::abs(relative),relative));
    return add(mul(wide(std::fabs(input)),wide(0.1f)),wide(quadratic));
}
// ELF 082A0685..082A068B and 0829F960 use wrapping 32-bit gear arithmetic.
inline int shiftedGear(int gear,int change)
{
    const std::uint32_t sum=static_cast<std::uint32_t>(gear)+static_cast<std::uint32_t>(change);
    int result; std::memcpy(&result,&sum,sizeof(result)); return result;
}
// ELF 082A5F0D..082A5F47 / 082A5FA0..082A5FD2: the index sees a float
// coordinate; the fraction and interpolated return remain live.
inline Real curveSample(Real coordinate,const float* samples)
{
    const int index=toIntTruncate(wide(store(coordinate)));
    const Real fraction=sub(coordinate,wide(static_cast<float>(index)));
    return add(mul(fraction,wide(samples[index+1])),mul(sub(wide(1),fraction),wide(samples[index])));
}
// ELF 082A5ED9..082A5F07: signed CVTSI2SS inputs, live division and upper clamp.
inline Real gearCurve(int gear,int gears,const float* samples)
{
    const int selected=gear<0 ? 0 : gear>gears ? gears : gear;
    Real ratio=div(wide(static_cast<float>(selected)),wide(static_cast<float>(gears)));
    if (greater(ratio,wide(1))) ratio=wide(1);
    return curveSample(mul(ratio,wide(100)),samples);
}
// ELF 082A5F88..082A5F9A: unordered RPM selects one before indexing.
inline Real torqueCurve(float rpm,const float* samples,float torque)
{
    const Real magnitude=wide(std::fabs(rpm));
    return mul(curveSample(mul(less(magnitude,wide(1)) ? magnitude : wide(1),wide(100)),samples),wide(torque));
}
// ELF 082A0601..082A0636: the clutch product spills before the curve call.
inline float carTorqueFactor(int gear,float throttle,unsigned char clutch,float soundInput)
{
    Real value=wide(throttle);
    if (gear>0 ? !greater(value,wide(0)) : greater(value,wide(0))) value=wide(0);
    if (clutch) value=mul(value,wide(soundInput));
    return store(value);
}
// ELF 082A0750..082A0766; only table elements 1..5 at 08989EA0 are reachable.
inline float fixedGearRatio(int gear)
{
    const float ratios[5]={4,2,1.5f,1.25f,1};
    return ratios[gear<=0 ? 0 : gear>=6 ? 4 : gear-1];
}
// ELF 082A2FA0..082A2FF9; double the mapped angle, multiply by float pi, divide by 360.
inline Real wantedAngle(float input,float maximum,float initial)
{
    Real value=wide(input);
    if (less(value,wide(-1))) value=wide(-1);
    if (greater(value,wide(1))) value=wide(1);
    const Real mapped=add(mul(sub(wide(maximum),wide(initial)),value),wide(initial));
    return div(mul(add(mapped,mapped),wide(3.1415927f)),wide(360));
}
// ELF 082A3000..082A302F; the step and selected angle never spill.
inline Real approachAngle(float wanted,float dt,float angle,float speed)
{
    const Real step=mul(mul(wide(0.01745329238474369f),wide(speed)),wide(dt));
    if (greater(wide(angle),wide(wanted))) {
        const Real next=sub(wide(angle),step);
        return !greater(wide(wanted),next) ? next : wide(wanted);
    }
    const Real next=add(wide(angle),step);
    return greater(wide(wanted),next) ? next : wide(wanted);
}
// ELF 082A1703..082A1727; unordered ratio passes through the upper clamp.
inline Real airDensity(float height,Real zeroAt)
{
    const Real ratio=div(wide(height),zeroAt);
    if (less(ratio,wide(0))) return wide(1);
    return sub(wide(1),greater(ratio,wide(1)) ? wide(1) : ratio);
}
// ELF 082A3041..082A306C: clamp the live sum, after its scratch float store.
inline Real accumulatedInput(float previous,float input,float dt)
{
    const Real sum=add(mul(mul(wide(input),wide(2.5f)),wide(dt)),wide(previous));
    store(sum);
    return less(sum,wide(-1)) ? wide(-1) : greater(sum,wide(1)) ? wide(1) : sum;
}
} } } }
#endif
