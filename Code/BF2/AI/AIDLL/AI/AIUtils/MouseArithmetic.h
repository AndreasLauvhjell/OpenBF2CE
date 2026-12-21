// [INFERRED] Placement of the dedicated mouse regulator expressions and selective stores.
#pragma once
#include "../../../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace mouse_arithmetic {
using namespace bf2x87;
inline Real sign(Real value)
{
    return quietGreater(value, wide(0)) ? wide(1)
        : quietGreater(wide(0), value) ? wide(-1) : wide(0);
}
// ELF 002CD13A..002CD172 / 002CD8A9..002CD8BB.
inline float skillLimit(float limit, float skill)
{
    return store(add(mul(sub(wide(4), wide(limit)), wide(skill)), wide(limit)));
}
// ELF 002CD178..002CD236 / 002CD3EE..002CD463: neither product nor derivative spills.
inline Real response(float error, float previous, float gain, float derivative,
                     float angularGain, float targetSpeed, float derivativeStep = 1.0f)
{
    Real feed = mul(wide(angularGain), wide(targetSpeed));
    if (sign(wide(error)) == sign(wide(targetSpeed))) feed = mul(feed, wide(.5f));
    return add(add(mul(mul(sub(wide(error), wide(previous)), wide(derivativeStep)), wide(derivative)),
                   mul(wide(gain), wide(error))), feed);
}
// ELF 002CD240..002CD273: the quotient is clamped live and added without a store.
inline Real pitchBias(float bias, float tweak)
{
    if (!quietGreater(wide(-.0001f), wide(bias))) return wide(0);
    const Real quotient = div(wide(bias), -wide(tweak));
    return quietGreater(wide(.75f), quotient) ? quotient : wide(.75f);
}
// ELF 002CD777..002CD7D2 / 002CD597..002CD5F6.
inline Real saturate(Real value)
{
    return quietGreater(bf2x87::abs(value), wide(4)) ? mul(sign(value), wide(4)) : value;
}
// ELF 002CD2DA..002CD375 / 002CD4A0..002CD521: the tests and clamps read ST0.
inline float bounded(Real value, float minimum, float maximum)
{
    if (quietGreater(wide(minimum), bf2x87::abs(value)) && value != wide(0))
        value = mul(sign(value), wide(minimum));
    if (quietGreater(-wide(maximum), value)) value = -wide(maximum);
    else if (quietGreater(value, wide(maximum))) value = wide(maximum);
    return store(value);
}
}}}}
#endif
