// Arithmetic shared by the native ELF regulator bodies and their numeric access seam.
#ifndef BF2_AI_CONTROLARITHMETIC_H
#define BF2_AI_CONTROLARITHMETIC_H
#if !defined(_MSC_VER)
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace control_arithmetic {
using R = bf2x87::Real;
using bf2x87::wide;

struct Acceleration { float x, y, z; };
// ELF 002B69B0/002B6D30/002B73E0: changes store before the timer call;
// the reciprocal stays live until all three acceleration stores.
inline Acceleration acceleration(float x, float y, float z, float dt)
{
    const R inverse = wide(1.0f) / wide(dt);
    return {bf2x87::store(wide(x) * inverse), bf2x87::store(wide(y) * inverse),
            bf2x87::store(inverse * wide(z))};
}

// ELF 002B670D..002B6742 and 002B67B3..002B67F0.
inline float ahead(float facing, float position)
{
    return bf2x87::store(wide(facing) * wide(100.0f) + wide(position));
}
inline bool outside(float targetX, float targetZ, float positionX, float positionZ, float distance)
{
    const R x = wide(targetX) - wide(positionX), z = wide(targetZ) - wide(positionZ);
    const R y = wide(0.0f) - wide(0.0f);
    return ((y * y + x * x) + z * z) > wide(distance) * wide(distance);
}

inline R sign(R value) { return value > wide(0) ? wide(1) : value < wide(0) ? wide(-1) : wide(0); }
inline R clamp(R value)
{
    return value < wide(-1) ? wide(-1) : value > wide(1) ? wide(1) : value;
}

inline R dotYXZ(R x, R y, R z, float a, float b, float d)
{
    return (y * wide(b) + x * wide(a)) + z * wide(d);
}

// ELF 002C8A80: the interpolation and subtraction remain live until the pitch argument.
inline float quickPitch(float height, float maximum, float farPitch, float nearPitch)
{
    const R factor = clamp(wide(height) / wide(maximum));
    return bf2x87::store(wide(nearPitch) + (wide(farPitch) - wide(nearPitch)) *
                              (wide(1.0f) - (factor + wide(1.0f)) * wide(0.5f)));
}

// ELF 002C92D0: only the final scaled input stores; roll negates that stored value.
inline float attitude(int axis, float wanted, float current, float speed, float maximumInput,
                      float maximumSpeed, float feedForward, float maximumDifference, float rateDifference)
{
    R desired = clamp((wide(wanted) - wide(current)) / wide(maximumDifference));
    if (axis == 0) desired = -desired;
    const R response = clamp(((desired * wide(maximumSpeed) - wide(feedForward)) - wide(speed)) / wide(rateDifference));
    const float stored = bf2x87::store(response * wide(maximumInput));
    return axis == 2 ? -stored : stored;
}

// ELF 002C9450: factor, its square and selected gain remain live through the argument store.
inline float speedPitch(float speed, float limit, float minimumPitch, float additional, float maximumPitch)
{
    R factor = (bf2x87::abs(wide(speed)) - wide(limit)) / wide(5.0f);
    if (factor > wide(1.0f)) factor = wide(1.0f);
    return bf2x87::store(((factor * factor) * wide(limit == 0.0f ? maximumPitch : additional)) * sign(wide(speed)) + wide(minimumPitch));
}

// ELF 002B09C0: extents store first; line coefficients, quotients and endpoint products stay live.
inline int intersectionLine(float x0, float y0, float x1, float y1, float nx, float ny,
                            float px, float py, float dx, float dy, float& outX, float& outY)
{
    const R mnx = -wide(nx);
    const R offset = -(wide(ny) * wide(px) + mnx * wide(py));
    const R at0 = (wide(ny) * wide(x0) + mnx * wide(y0)) + offset;
    const R at1 = (wide(ny) * wide(x1) + mnx * wide(y1)) + offset;
    if (ny > 0.0f)
    {
        const R t = at1 / (wide(dx) * wide(ny));
        if (t >= wide(0) && t <= wide(1)) {
            outY = y1; outX = bf2x87::store(wide(x1) - wide(dx) * t); return 1;
        }
    }
    else if (ny < 0.0f)
    {
        const R t = -at0 / (wide(dx) * wide(ny));
        if (t >= wide(0) && t <= wide(1)) {
            outY = y0; outX = bf2x87::store(wide(x0) + wide(dx) * t); return 1;
        }
    }
    if (nx > 0.0f)
    {
        const R t = at1 / (wide(dy) * mnx);
        if (!(t >= wide(0) && t <= wide(1))) return 0;
        outX = x1; outY = bf2x87::store(wide(y1) - t * wide(dy));
    }
    else if (nx < 0.0f)
    {
        const R t = -at0 / (wide(dy) * mnx);
        if (!(t >= wide(0) && t <= wide(1))) return 0;
        outX = x0; outY = bf2x87::store(t * wide(dy) + wide(y0));
    }
    else return 0;
    return 1;
}
inline int intersection(float x0, float y0, float x1, float y1, float nx, float ny,
                        float px, float py, float& outX, float& outY)
{
    if (px < x0 || x1 < px || py < y0 || y1 < py) return 0;
    const float dx = bf2x87::store(wide(x1) - wide(x0));
    const float dy = bf2x87::store(wide(y1) - wide(y0));
    if (dx == 0.0f || dy == 0.0f) { outX = px; outY = py; return 1; }
    return intersectionLine(x0, y0, x1, y1, nx, ny, px, py, dx, dy, outX, outY);
}

// ELF 002B0C30/002B0DF0: the timer and its later copy spill, while rate,
// error, relative error and the selected gain remain live through the clamp.
inline void linear(float target, float current, float previous, float& control,
                   float gain, float lookAhead, float scale, float dt)
{
    const R rate = (wide(current) - wide(previous)) / wide(dt);
    R error = wide(target) - (wide(lookAhead) * rate + wide(current));
    const R direction = sign(error);
    if (error < wide(0)) error = -error;
    const R relative = target != 0.0f ? error / bf2x87::abs(wide(target)) : error;
    float step;
    if (!(rate * direction <= wide(0)))
    {
        if (wide(scale) * wide(0.01f) > relative) step = 0.02f;
        else if (wide(scale) * wide(0.05f) > relative) step = 0.27f;
        else step = wide(scale) * wide(0.1f) > relative ? 0.55f : 1.0f;
    }
    else
    {
        if (wide(scale) * wide(0.01f) > relative) return;
        if (wide(scale) * wide(0.05f) > relative) step = 0.02f;
        else if (wide(scale) * wide(0.1f) > relative) step = 0.27f;
        else step = wide(scale) * wide(0.4f) > relative ? 0.55f : 1.0f;
    }
    const R next = wide(control) - (error * ((direction * wide(gain)) * wide(dt))) * wide(step);
    control = bf2x87::store(next);
    control = bf2x87::store(clamp(next));
}

// ELF 002B0FE0/002B1170: scaled thresholds and the final K*(error*(dt*(sign*gain))).
inline void angle(float value, float change, float& control, float gain, float lookAhead, float scale, float dt)
{
    const R rate = wide(change) / wide(dt);
    R error = rate * wide(lookAhead) + wide(value);
    const R direction = sign(error);
    if (error < wide(0)) error = -error;
    float k;
    if (!(rate * direction <= wide(0)))
    {
        if (wide(scale) * wide(0.0174532924f) > error) k = 28.6478882f;
        else k = wide(scale) * wide(0.0349065848f) > error ? 57.2957764f : 85.9436646f;
    }
    else
    {
        if (wide(scale) * wide(0.00872664619f) > error) return;
        if (wide(scale) * wide(0.0174532924f) > error) k = 0.572957754f;
        else if (wide(scale) * wide(0.0349065848f) > error) k = 11.4591551f;
        else k = wide(scale) * wide(0.0698131695f) > error ? 45.8366203f : 57.2957764f;
    }
    const R next = wide(control) - wide(k) * (error * (wide(dt) * (direction * wide(gain))));
    control = bf2x87::store(next);
    control = bf2x87::store(clamp(next));
}

// ELF 002B1B90: the public float arguments are reloads; the control store does not pop.
inline void internal(float errorValue, float level, float factor, float rate, float& control)
{
    R error = wide(errorValue);
    const R direction = sign(error);
    if (error < wide(0)) error = -error;
    float k;
    if (!(direction * wide(rate) <= wide(0)))
        k = level < 1.0f ? 28.6478882f : level < 2.0f ? 57.2957764f : 85.9436646f;
    else
    {
        if (level < 0.5f) return;
        k = level < 1.0f ? 0.572957754f : level < 2.0f ? 11.4591551f : level < 4.0f ? 45.8366203f : 57.2957764f;
    }
    const R next = wide(control) - wide(k) * (error * wide(factor));
    control = bf2x87::store(next);
    control = bf2x87::store(clamp(next));
}

struct LimitedArguments { float error, level, factor, rate; };
// ELF 002B1870/002B1930/002B1A00/002B1AC0: all four outgoing arguments
// narrow; acceleration's overwritten limitDegrees slot is a non-popping store.
inline LimitedArguments limited(float value, float change, float gain, float lookAhead,
                                float degrees, float limit, float range, float dt, bool acceleration)
{
    const R rate = wide(change) / wide(dt);
    const R error = rate * wide(lookAhead) + wide(value);
    const R ratio = error / (wide(degrees) * wide(0.0174532924f));
    const R level = acceleration ? bf2x87::abs(rate) / wide(range) : bf2x87::abs(wide(limit)) / wide(range);
    return {bf2x87::store(error), bf2x87::store(level > ratio ? level : ratio),
            bf2x87::store(wide(dt) * (sign(error) * wide(gain))), bf2x87::store(rate)};
}

// ELF 002B1CE0: gain and time-squared stores retain live copies; travel is
// stored before its absolute-value test, and next divides by the stored square.
inline void adaptive(float target, float current, float& previousValue, float& previousRate,
                     float& controlChange, float& gain, float strength, float& control, float dt)
{
    const R rate = (wide(previousValue) - wide(current)) / wide(dt);
    const R acceleration = (rate - wide(previousRate)) / wide(dt);
    R g = wide(gain);
    if (controlChange != 0.0f)
    {
        const R measured = acceleration / wide(controlChange);
        if (bf2x87::abs(g) + bf2x87::abs(g) > bf2x87::abs(measured) || wide(1e-06f) > g)
        {
            g = measured * wide(0.2f) + g * wide(0.8f);
            gain = bf2x87::store(g);
        }
    }
    const R diff = wide(target) - wide(current);
    const R direction = sign(diff);
    const R time = rate / bf2x87::abs(g);
    const R square = time * time;
    const float storedSquare = bf2x87::store(square);
    const R rateTime = rate * time;
    const R travel = (g * -direction) * square + rateTime;
    const R remaining = wide(target) - (wide(current) + travel);
    const float storedTravel = bf2x87::store(travel);
    const R magnitude = bf2x87::abs(diff);
    if (remaining != wide(0))
    {
        const R remainingSign = sign(remaining);
        if (direction != remainingSign)
        {
            controlChange = bf2x87::store(wide(strength) * direction + wide(control));
            control = bf2x87::store(-direction * wide(strength));
        }
        else if (!(bf2x87::abs(wide(storedTravel)) * wide(10.0f) > magnitude))
        {
            const R next = direction * wide(strength);
            controlChange = bf2x87::store(wide(control) - next);
            control = bf2x87::store(next);
        }
        else
        {
            const R next = (direction * wide(strength)) * (((magnitude + rateTime) * wide(-2.0f)) / wide(storedSquare));
            controlChange = bf2x87::store(wide(control) - next);
            control = bf2x87::store(next);
        }
    }
    previousValue = current;
    previousRate = bf2x87::store(rate);
}
}}}}
#endif
#endif
