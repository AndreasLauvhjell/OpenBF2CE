// Selective stores in the dedicated AI navigation and aiming expressions.
#ifndef BF2_AI_NAVIGATIONARITHMETIC_H
#define BF2_AI_NAVIGATIONARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace navigation_arithmetic {
using bf2x87::wide;
using R = bf2x87::Real;

// [INFERRED] helper placement. ELF 0019DAC9..0019DADD: FCMOVBE also selects one for unordered.
inline float hearingSpeedRatio(float magnitude, R maximum)
{
    const R ratio=wide(magnitude)/maximum;
    return bf2x87::store(ratio>wide(1) ? ratio : wide(1));
}

// ELF 001942D9..001942ED: compare the live speed product; unordered selects three.
inline float lookAheadRange(R speed,float timeStep)
{
    const R range=speed*wide(timeStep);
    return bf2x87::store(range>wide(3) ? range : wide(3));
}

// ELF 00191E68..00191E96 and 00191FC3..00191FEF: non-popping difference stores.
inline R distanceSquared(float ax, float ay, float az, const Vec3& b)
{
    const R x = wide(ax) - wide(b.x);
    const R y = wide(ay) - wide(b.y);
    const R z = wide(az) - wide(b.z);
    return (y * y + x * x) + z * z;
}

inline R distanceSquared(const float* a, const Vec3& b)
{
    return distanceSquared(a[0], a[1], a[2], b);
}

inline R distanceSquared(const Vec3& a, const Vec3& b)
{
    return distanceSquared(a.x, a.y, a.z, b);
}

// ELF 00192B14..00192B62 / 00192B92..00192BE9 and 00194736..001949B7:
// differences stay live through the root, including the non-popping vector stores.
inline R distance(const Vec3& a, const Vec3& b)
{
    const R x=wide(a.x)-wide(b.x), y=wide(a.y)-wide(b.y), z=wide(a.z)-wide(b.z);
    bf2x87::store(x); bf2x87::store(y); bf2x87::store(z);
    return bf2x87::rootFloat((y*y+x*x)+z*z);
}

// ELF 00192976..001929B9 and 00192A2F..00192A80: the second probe starts at the
// stored first endpoint; neither scale product spills before its add/subtract.
inline float probe(float origin, float axis)
{
    const R product=wide(axis)*wide(2);
    bf2x87::store(product);
    return bf2x87::store(product+wide(origin));
}
inline float oppositeProbe(float endpoint, float axis)
{
    const R product=wide(axis)*wide(2);
    bf2x87::store(product);
    const R doubled=product*wide(2);
    bf2x87::store(doubled);
    return bf2x87::store(wide(endpoint)-doubled);
}

// ELF 00193A51..00193B5C: edge length, margin and adjusted parameter stay live.
inline R portalParameter(const Vec2& a, const Vec2& b, float parameter, float radius)
{
    const R x = wide(b.x) - wide(a.x), y = wide(b.y) - wide(a.y);
    const float storedX=bf2x87::store(x), storedY=bf2x87::store(y);
    const R length = bf2x87::rootFloat(x*x + y*y);
    const R inverse=wide(1)/length;
    bf2x87::store(wide(storedX)*inverse);
    bf2x87::store(inverse*wide(storedY));
    const R along = length * wide(parameter), half = length * wide(0.5f);
    R margin = wide(radius) * wide(0.8f);
    if (!(margin > wide(1))) margin = wide(1);
    if (!(half > margin)) margin = half;
    R t = wide(parameter);
    if (!(half > along)) {
        if (along > length - margin) t = wide(1) - margin / length;
    } else if (margin > along) {
        t = margin / length;
    }
    bf2x87::store(t);
    return t > wide(1) ? wide(1) : t;
}

// ELF 00193B1B..00193BB0 / 00193DCF..00193E56: interpolation has no intermediate spill.
inline void portalPoint(const Vec3& a, const Vec3& b, R t, Vec3& output)
{
    const R x = wide(b.x) - wide(a.x), y = wide(b.y) - wide(a.y), z = wide(b.z) - wide(a.z);
    bf2x87::store(x); bf2x87::store(y); bf2x87::store(z);
    const R px=x*t, py=y*t, pz=z*t;
    bf2x87::store(px); bf2x87::store(py); bf2x87::store(pz);
    const R ox=px+wide(a.x), oy=py+wide(a.y), oz=pz+wide(a.z);
    bf2x87::store(ox); bf2x87::store(oy); bf2x87::store(oz);
    output.x = bf2x87::store(ox);
    output.y = bf2x87::store(oy);
    output.z = bf2x87::store(oz);
}

// ELF 001CDA00..001CDA13: ten additions and the scale stay live until the caller's store.
inline R averagePitch(const float* values)
{
    R sum = wide(0);
    for (int i = 0; i < 10; ++i) sum = sum + wide(values[i]);
    return sum * wide(0.1f);
}

// ELF 00194A7D..00194B4F: height spills before the SSE compare; unordered height continues.
inline bool arrived(float x, float y, float z, float px, float py, float pz,
                    bool soldier, float soldierDistance, float arriveDistance,
                    bool last, float radius)
{
    const float height = bf2x87::store(wide(y) - wide(py)); // ELF 00194A87
    if (std::fabs(height) > 3.0f) return false;
    R limit = wide(soldierDistance);
    if (!soldier) {
        limit = wide(arriveDistance);
        if (!(limit > wide(1))) limit = wide(1);
        if (last) {
            const R outer = wide(radius) - wide(1);
            if (outer > limit) limit = outer;
        }
    }
    const R dx = wide(x) - wide(px), dz = wide(z) - wide(pz);
    const R dy = wide(0) - wide(0);
    return limit * limit > (dy * dy + dx * dx) + dz * dz;
}
}}}}
#endif
#endif
