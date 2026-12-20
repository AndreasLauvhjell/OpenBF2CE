// Engine AI adapter values and their selective stores.
// [INFERRED] Helper names and grouping; instruction ranges accompany each expression.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace adapter_event_arithmetic {
using bf2x87::wide;
using bf2x87::Real;

// bf2 08415110..084151A2 / 084151B0..08415242: convert and clamp live;
// FCMOVBE retains an unordered product in X/Y, as does FCMOVNBE in Z.
inline float rotationDegrees(float degrees)
{
    Real value=wide(degrees)*wide(.017453292f);
    if (wide(-3.1415927f)>value) value=wide(-3.1415927f);
    else if (value>wide(3.1415927f)) value=wide(3.1415927f);
    return bf2x87::store(value);
}

// bf2 084231CF..0842320E: elapsed time stores as float; the correction,
// skill/deviation/scale products and final combination remain live.
inline float botDeviation(double now,double since,float correction,float skill,float deviation,float scale)
{
    const float elapsed=bf2x87::store(wide(now)-wide(since));
    Real rate=wide(elapsed)*wide(correction);
    if (rate>wide(1)) rate=wide(1);
    Real factor=wide(1)-rate;
    Real strength=wide(1)-wide(skill);
    factor=factor*wide(.5f);
    strength=strength*wide(deviation);
    factor=factor+wide(.5f);
    strength=strength*wide(scale);
    return bf2x87::store(factor*strength);
}

// bf2 0842F6BF..0842F6D6: the ratio getter is float-exact; no product,
// reciprocal or scale result stores before the final settings field.
inline float switchTeamRatio(float percent)
{
    return bf2x87::store((wide(1)/(wide(percent)*wide(.0099999998f)))*wide(100));
}
}}}}
#endif
