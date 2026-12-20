// [INFERRED] Shared placement for dedicated player-control expressions.
#pragma once
#include "../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate instead of 30
#include "../Platform/X87Compat.h"
#include "SoldierContactArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace soldier_input_arithmetic {
using namespace bf2x87;
// ELF 0819CEB0..0819CEC3: publish the difference, compare the live value; unordered continues.
inline bool timeoutExpired(float& timeout,float dt)
{
    const Real remaining=sub(wide(timeout),wide(dt));
    timeout=store(remaining);
    return greaterEqual(wide(0),remaining);
}
// ELF 0819CC7C..0819CCD8: live square root, lower unordered clamp and division.
inline float listenerObstruction(const Vec3& velocity)
{
    Real value=sub(bf2x87::abs(drag_arithmetic::root(
        soldier_contact_arithmetic::squaredXYZ(soldier_contact_arithmetic::load(velocity)))),wide(0.1f));
    if (!greater(value,wide(0))) value=wide(0);
    value=div(value,wide(30));
    return store(greater(value,wide(1)) ? wide(1) : value);
}
// ELF 081AD04B..081AD090: truncate the live product to int64, then add the tick as an integer.
inline std::int32_t manDownDelay(float seconds)
{ return lowWord(toInt64Truncate(mul(wide(seconds),wide(tickrate::ticksPerSecondF())))); }
inline std::int32_t manDownDeadline(std::int32_t delay,unsigned tick)
{ return lowWord(static_cast<std::int64_t>(static_cast<unsigned>(delay)+tick)); }
// ELF 0819DF64..0819DF97: only the first ratio spills before use.
inline float ammoAverage(float current,float maximum,float running,bool first)
{
    const Real ratio=div(wide(current),wide(maximum));
    return store(first ? ratio : mul(add(ratio,wide(running)),wide(0.5f)));
}
// ELF 0819DF99..0819DFD2: live clamp; FLOOR takes double and spills float before CVTTSS2SI.
inline int ammoGauge(float running)
{
    Real value=mul(wide(running),wide(15));
    if (greater(wide(0),value)) value=wide(0);
    else value=greater(value,wide(15)) ? wide(15) : value;
    return toIntTruncate(wide(store(wide(::floor(storeDouble(value))))));
}
// ELF 0819E687..0819E69F compares the live sum while publishing its float copy.
inline bool snapWheel(float position,float extent,float& hit)
{
    const Real adjusted=add(wide(extent),wide(hit));
    hit=store(adjusted);
    return greater(wide(1),bf2x87::abs(sub(wide(position),adjusted)));
}
// ELF 0819E02F..0819E05D: float product, CVTTSS2SI, unsigned tick addition.
inline unsigned deadline(unsigned tick,float seconds)
{ return tick+static_cast<unsigned>(toIntTruncate(wide(store(mul(wide(tickrate::ticksPerSecondF()),wide(seconds)))))); }
// ELF 0819E0F6..0819E12C: the doubled draw reaches double CEIL before its float spill.
inline int majorAxis(float draw)
{
    const Real unit=mul(wide(0.000000059604645f),wide(draw));
    const double argument=storeDouble(add(wide(0),add(unit,unit)));
    return toIntTruncate(wide(store(wide(::ceil(argument)))));
}
// ELF 0819E239..0819E2E9 and 0819E360..0819E414: inverse range times draw first.
inline float unmannedAxis(float draw,float bound,float direction,bool major)
{
    const Real unit=mul(wide(0.000000059604645f),wide(draw));
    if (major) return store(mul(add(mul(unit,sub(wide(1),wide(bound))),wide(bound)),wide(direction)));
    const Real minimum=-wide(bound);
    return store(add(mul(unit,sub(wide(bound),minimum)),minimum));
}
} } } }
#endif
