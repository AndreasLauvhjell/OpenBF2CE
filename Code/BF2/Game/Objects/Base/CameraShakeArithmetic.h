// [INFERRED] Placement of the dedicated ELF expressions around the camera
// explosion shake's library call.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace camera_shake_arithmetic {
using namespace bf2x87;
struct ExplosionShake { float remaining; float amplitude; float argument; };
// ELF 081DC639..081DC6B3 / 081DC779..081DC7E7: difference copies do
// not feed the norm, and strength is compared live before the winner store.
inline Real closeVehicleStrength(const Vec3& own,const Vec3& other,float range)
{
    const Real x=sub(wide(other.x),wide(own.x)),y=sub(wide(other.y),wide(own.y));
    const Real z=sub(wide(other.z),wide(own.z));
    store(x);const Real xx=mul(x,x);
    store(y);const Real yy=mul(y,y);
    store(z);const Real zz=mul(z,z);
    const Real distance=rootFloat(add(zz,add(yy,xx))); // ELF SQRTF 081DC82C / 081DC819
    return div(sub(wide(range),distance),wide(range));
}
// ELF 081DC46A..081DC4A0: the length remains live through the speed test.
inline Real speed(const Vec3& velocity)
{
    return rootFloat(add(add(mul(wide(velocity.x), wide(velocity.x)),
                              mul(wide(velocity.y), wide(velocity.y))),
                         mul(wide(velocity.z), wide(velocity.z))));
}
// ELF 081DC4B9..081DC4F8: no range, quotient or clamp spill before amplitude.
inline float speedAmplitude(Real speed, float start, float maximum, float amplitude)
{
    const Real range = sub(wide(maximum), wide(start));
    Real scale = wide(1);
    if (quietGreater(range, wide(0)))
    {
        scale = div(sub(speed, wide(start)), range);
        if (quietGreater(wide(0), scale))
            scale = wide(0);
        else if (quietGreater(scale, wide(1)))
            scale = wide(1);
    }
    return store(mul(scale, wide(amplitude)));
}
// ELF 081DC38E..081DC3AE / 081DC407..081DC427: compare the live phase;
// wrap it before its final float store, retaining the earlier non-popping store.
inline float advancePhase(float phase, float deltaTime, float frequency)
{
    const Real next = add(mul(wide(deltaTime), wide(frequency)), wide(phase));
    float result = store(next);
    if (quietGreater(next, wide(1)))
        result = store(sub(next, wide(1)));
    return result;
}
// ELF 081DC321..081DC366 (Camera::updateCameraShake): the remaining time is
// stored with a non-popping FST and divided live; progress, its complement, the
// amplitude product and the sine argument stay wide until their float stores.
inline ExplosionShake explosionShake(float remaining, float deltaTime, float shakeTime,
                                     float amplitude, float magnitude, float twoPi, float frequency)
{
    const Real left = sub(wide(remaining), wide(deltaTime));
    const Real progress = sub(wide(1.0f), div(left, wide(shakeTime)));
    return {store(left),
            store(mul(sub(wide(1.0f), progress), mul(wide(amplitude), wide(magnitude)))),
            store(mul(mul(progress, wide(twoPi)), wide(frequency)))};
}
} } } }
#endif
