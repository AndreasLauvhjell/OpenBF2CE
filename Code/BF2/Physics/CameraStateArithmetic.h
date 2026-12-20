// [INFERRED] Placement of dedicated overhead-camera replication arithmetic.
#pragma once
#include "RotationNetworkArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace camera_state_arithmetic {
using namespace bf2x87;
// ELF 0823C7FC..0823C838: speed is a live product on transmission.
inline unsigned pack(float value,Real speed)
{ return soldier_network_arithmetic::pack(mul(add(div(wide(value),speed),wide(1)),wide(.5f)),255); }
// ELF 0823CDA5..0823CE1B: quotient and magnitude spill, centre stays live.
inline float unpack(unsigned code,float speed)
{
    const float unit=soldier_network_arithmetic::ratio(code,255);
    Real centre=sub(add(wide(unit),wide(unit)),wide(1));
    if (greaterEqual(wide(0.0078431377f),bf2x87::abs(wide(store(centre))))) centre=wide(0);
    return store(mul(centre,wide(speed)));
}
// ELF 0823D1F7..0823D2E4: span, differences, fraction and products stay live.
inline bool interpolate(float time,float lowerTime,float upperTime,const Vec3& lower,
                        const Vec3& upper,float maximum,Vec3& result)
{
    const Real span=sub(wide(upperTime),wide(lowerTime));
    const Real x=sub(wide(upper.x),wide(lower.x)),y=sub(wide(upper.y),wide(lower.y)),z=sub(wide(upper.z),wide(lower.z));
    const Real square=add(add(mul(x,x),mul(y,y)),mul(z,z));
    if (!greater(span,wide(0)) || !greater(wide(500),span)
        || !greater(mul(wide(maximum),wide(maximum)),square)) return false;
    const Real fraction=greaterEqual(wide(1),span) ? wide(1) : div(sub(wide(time),wide(lowerTime)),span);
    result={store(add(mul(x,fraction),wide(lower.x))),store(add(mul(y,fraction),wide(lower.y))),
        store(add(mul(z,fraction),wide(lower.z)))};
    return true;
}
// ELF 0823D0BC..0823D166: gate uses live difference, clamp reloads its float copy.
inline bool extrapolate(Real time,float newest,unsigned maximum,const Vec3& position,
                        float panX,float panZ,Vec3& result)
{
    const Real elapsed=sub(time,wide(newest));
    if (!greaterEqual(wide(maximum),elapsed)) return false;
    const Real stored=wide(store(elapsed));
    const Real seconds=div(greater(stored,wide(maximum))?wide(maximum):stored,wide(1000));
    result={store(add(wide(position.x),mul(seconds,wide(panX)))),store(add(wide(0),wide(position.y))),
        store(add(mul(seconds,wide(panZ)),wide(position.z)))};
    return true;
}
} } }
#endif
