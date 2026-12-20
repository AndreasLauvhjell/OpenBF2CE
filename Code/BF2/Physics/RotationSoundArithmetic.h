// Native dedicated rotation-sound level expressions.
#pragma once
#include "../Platform/X87Compat.h"
#include "../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rotation_sound_arithmetic {
using namespace bf2x87;
// ELF 081EBE42..081EBF27: first axis tests use live sums; the fallback axis
// selection and the chosen numerator reload their binary32 copies.
inline float target(const Vec3& speed,const Vec3& continuous,const Vec3& maximum)
{
    const Real x=add(bf2x87::abs(wide(speed.x)),bf2x87::abs(wide(continuous.x)));
    const Real y=add(bf2x87::abs(wide(continuous.y)),bf2x87::abs(wide(speed.y)));
    const Real z=add(bf2x87::abs(wide(speed.z)),bf2x87::abs(wide(continuous.z)));
    const float saved[]={store(x),store(y),store(z)};
    const int axis=greater(x,y)&&greater(x,z) ? 0 :
        (!greater(wide(saved[1]),wide(saved[2])) ? 2 : 1);
    const float caps[]={maximum.x,maximum.y,maximum.z};
    const float offsets[]={continuous.x,continuous.y,continuous.z};
    const Real range=add(bf2x87::abs(wide(caps[axis])),bf2x87::abs(wide(offsets[axis])));
    return greater(range,wide(0)) ? store(div(wide(saved[axis]),mul(range,wide(3)))) : 0;
}
} } } }
#endif
