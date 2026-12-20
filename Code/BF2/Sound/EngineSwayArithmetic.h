// [INFERRED] Private helper placement for the recovered engine-sound bodies.
#pragma once
#include "../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate instead of 30
#include "../Platform/X87Compat.h"
#include "../Math/Vec3.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace engine_sway_arithmetic {
using namespace bf2x87;

struct Noise { Real low, range, delay; };

// Refresh parameters retain the live root and gain except on the SQRTF fallback.
inline Noise noiseParameters(float rpm, float material, float wheel, const Vec3& velocity)
{
    const Real reciprocal = div(wide(6.5f), add(mul(wide(rpm), wide(5.0f)), wide(1.0f)));
    Real amount = mul(reciprocal, mul(mul(wide(0.1f), wide(material)), wide(wheel)));
    const Real squared = add(add(mul(wide(velocity.x), wide(velocity.x)),
                                mul(wide(velocity.y), wide(velocity.y))),
                            mul(wide(velocity.z), wide(velocity.z)));
    Real speed = squareRoot(squared);
    if (isNaN(speed))
    {
        amount = wide(store(amount));
        speed = wide(std::sqrt(store(squared))); // ELF SQRTF 083F2339
    }
    const Real low = mul(amount, wide(-0.30000001f));
    Real delay = div(speed, wide(tickrate::ticksPerSecondF()));
    const Real range = sub(amount, low);
    delay = sub(add(mul(delay, wide(23.0f)), wide(2.0f)), wide(0.0f));
    return {low, range, delay};
}

inline float noise(const Noise& parameters, float draw)
{
    const Real unit = mul(wide(draw), wide(0.000000059604645f));
    return store(add(mul(parameters.range, unit), parameters.low));
}

inline int countdown(const Noise& parameters, float draw)
{
    const Real unit = mul(wide(draw), wide(0.000000059604645f));
    const float value = store(add(mul(parameters.delay, unit), wide(0.0f)));
    return toIntTruncate(wide(value));
}

// Duration after changing gear; the integer conversion precedes the live division.
inline float duration(float gearMinusOne, float first, float last)
{
    const Real factor = div(wide(gearMinusOne), wide(5.0f));
    return store(add(wide(first), mul(factor, sub(wide(last), wide(first)))));
}

// A downshift consumes the live amplitude; engine-off consumes its float copy.
inline float amplitude(float gear, float first, float last, float time,
                       bool downshift, bool engineOn)
{
    const Real value = mul(add(mul(sub(wide(last), wide(first)), wide(gear)),
                               wide(first)), wide(time));
    const float copy = store(value);
    if (downshift)
        return store(mul(value, wide(0.5f)));
    return engineOn ? copy : store(mul(wide(0.0f), wide(copy)));
}

// fmodf's exact float remainder stays live through both phase multiplications.
inline float phase(float remainder, float gear, float first, float last)
{
    const Real scaled = mul(wide(remainder), wide(0.85000002f));
    const Real frequency = add(mul(sub(wide(last), wide(first)), wide(gear)), wide(first));
    return store(mul(scaled, frequency));
}
}}}
#endif
