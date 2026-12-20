// Selective stores in the dedicated AI decision expressions.
#ifndef BF2_AI_DECISIONARITHMETIC_H
#define BF2_AI_DECISIONARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace decision_arithmetic {
using bf2x87::wide;
using R = bf2x87::Real;

// ELF 002B8245, 0018CEC5: subtract without a binary64 store before the comparison.
inline bool elapsedLess(double now, double last, double limit)
{
    return wide(now) - wide(last) < wide(limit);
}

// ELF 002CBD01..002CBD3B: differences, squares and expanded radius remain live.
inline bool needsUpdate(float x, float y, float px, float py, float radius)
{
    const R dx = wide(x) - wide(px), dy = wide(y) - wide(py);
    const R distance = dy * dy + dx * dx;
    if (wide(radius) * wide(radius) > distance) return true;
    const R outer = wide(radius) + wide(1.5f);
    return distance > outer * outer;
}

// ELF 002C6FBE..002C6FCC / 002C7678..002C7688: final stores at 002C6EC4 / 002C7688.
inline float skill(float value, float scale)
{
    return bf2x87::store(wide(1) - (wide(1) - wide(value)) * wide(scale));
}

// ELF 002C7196..002C71D2: non-popping stores do not narrow the differences.
inline bool closeTarget(float x, float y, float px, float py, float range)
{
    const R dx = wide(x) - wide(px), dy = wide(y) - wide(py);
    return wide(range) > dy * dy + dx * dx;
}

// ELF 0018C850/0018C920: unordered inclination resets; decay stores before the delta chain.
inline void inclination(float& value, float& delta)
{
    value = value > 0.01f ? bf2x87::store(wide(value) * wide(0.8f)) : 0.0f;
    const float change = delta;
    delta = 0.0f;
    value = bf2x87::store(wide(0.2f) * wide(change) + wide(value));
}

inline R clamp(R value, float low, float high)
{
    return wide(low) > value ? wide(low) : value > wide(high) ? wide(high) : value;
}

// ELF 002C8D70..002C8DB3: elevation narrows before the speed callback.
inline float elevation(float wanted, float current, float range, float maximum)
{
    return bf2x87::store(clamp((wide(wanted) - wide(current)) / wide(range), -1, 1) * wide(maximum));
}
// ELF 002C8DBE..002C8E3A: only the outgoing throttle narrows.
inline float heightThrottle(float elevation, float speed, float range, float minimum, float up)
{
    float value = bf2x87::store(clamp(clamp((wide(elevation) - wide(speed)) / wide(range), -1, 1) + wide(minimum), 0, 1));
    if (elevation > 0 && speed < 0 && up > 0) value = 1;
    return value;
}
// ELF 002C8E5E..002C8EED / 002C8EF2..002C8F98: square is stored before its sign flip.
inline float heightAttitude(float tilt, float speed, float angle, float maximum, float range, bool roll)
{
    R target = clamp(wide(tilt) / wide(angle), -1, 1);
    if (roll) target = -target;
    const R difference = (target * wide(maximum) - wide(speed)) / wide(range);
    R square = difference * difference;
    if (square > wide(1)) square = wide(1);
    const float stored = bf2x87::store(square);
    return (roll ? difference > wide(0) : difference < wide(0)) ? -stored : stored;
}

// ELF 002CAD9F..002CAE78: normalized target yaw is live; angle and control spill separately.
inline float yawControl(float target, float yaw, float speed, float maximum, float range, float& angle)
{
    R wanted = wide(target);
    if (wanted < wide(0)) wanted = wanted + wide(360.0f);
    R difference = wanted - wide(yaw);
    if (wide(-180.0f) > difference) difference = difference + wide(360.0f);
    else if (difference > wide(180.0f)) difference = difference - wide(360.0f);
    R response = ((-clamp(difference / wide(30.0f), -1, 1)) * wide(maximum) - wide(speed)) / wide(range);
    response = clamp(response, -1, 1);
    angle = bf2x87::store(difference);
    return bf2x87::store(response);
}
}}}}
#endif
#endif
