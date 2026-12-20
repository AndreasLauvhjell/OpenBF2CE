// Shared selective stores in the three information altitude samplers.
#ifndef BF2_AI_ALTITUDESAMPLING_H
#define BF2_AI_ALTITUDESAMPLING_H
#include "../../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai {
// ELF 002D9BCC..002D9C82, 002DC34F..002DC402, 002DC9CE..002DCA9C.
// Query the start and then the second step onward, retaining the final selected altitude.
template<class Query>
CoordinateScalar sampleInformationAltitude(const Vec3& direction, float length, Vec3 probe,
                                           float divisor, Query query)
{
    using bf2x87::wide;
    using R = bf2x87::Real;
    R lowest = wide(query(probe));
    const R fraction = wide(1.0f) / wide(divisor);
    const R dx = wide(direction.x) * fraction, dy = wide(direction.y) * fraction,
            dz = wide(direction.z) * fraction;
    const Vec3 step = {bf2x87::store(dx), bf2x87::store(dy), bf2x87::store(dz)};
    R travelled = wide(length) / wide(divisor);
    const float storedStep = bf2x87::store(travelled);
    probe.x = bf2x87::store(dx + wide(probe.x));
    probe.y = bf2x87::store(dy + wide(probe.y));
    probe.z = bf2x87::store(dz + wide(probe.z));
    if (wide(length) > travelled)
    {
        do
        {
            probe.x = bf2x87::store(wide(step.x) + wide(probe.x));
            probe.y = bf2x87::store(wide(step.y) + wide(probe.y));
            probe.z = bf2x87::store(wide(step.z) + wide(probe.z));
            const float distance = bf2x87::store(travelled);
            const float previous = bf2x87::store(lowest); // ELF 002D9C50..002D9C53 / 002DC3D1..002DC3D4
            const R altitude = wide(query(probe));
            travelled = wide(distance) + wide(storedStep);
            lowest = altitude > wide(previous) ? wide(previous) : altitude;
        }
        while (wide(length) > travelled);
    }
    return static_cast<CoordinateScalar>(lowest);
}
}}}
#endif
#endif
