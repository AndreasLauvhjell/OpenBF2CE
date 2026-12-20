// [INFERRED] Placement for native dedicated soldier replication expressions.
#pragma once
#include "../Platform/X87Compat.h"
#include "../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace soldier_network_arithmetic {
using namespace bf2x87;
// ELF 08246D16..08246D7C and the four physics-vector comparisons:
// previous minus current; only X spills before its magnitude is tested.
inline bool unchanged(const Vec3& previous,const Vec3& current)
{
    const Real epsilon=wide(1.1920929e-7f);
    return greaterEqual(epsilon,bf2x87::abs(wide(store(sub(wide(previous.x),wide(current.x))))))
        && greaterEqual(epsilon,bf2x87::abs(sub(wide(previous.y),wide(current.y))))
        && greaterEqual(epsilon,bf2x87::abs(sub(wide(previous.z),wide(current.z))));
}
// ELF 08247FC8..0824801D, 082483AE..082483FF, 08248EB0..08248F01:
// normalization and clamp stay live through scaling and truncating FISTP qword.
inline unsigned pack(Real value,unsigned maximum)
{
    if (greater(wide(0),value)) value=wide(0);
    else if (greater(value,wide(1))) value=wide(1);
    return static_cast<unsigned>(toInt64Truncate(mul(value,wide(maximum))));
}
inline unsigned packSigned(float value,float range,unsigned maximum)
{ return pack(mul(add(div(wide(value),wide(range)),wide(1)),wide(.5f)),maximum); }
// ELF 0824B739..0824B7A1 and movement-axis/ability decoders:
// unsigned FILD qword, quotient spill, live centre with a stored-magnitude deadzone.
inline float ratio(unsigned value,unsigned maximum)
{ return store(div(wide(static_cast<std::uint64_t>(value)),wide(maximum))); }
inline float unpackSigned(unsigned value,unsigned maximum,float threshold,float range)
{
    const float fraction=ratio(value,maximum);
    Real centre=sub(add(wide(fraction),wide(fraction)),wide(1));
    if (greaterEqual(wide(threshold),bf2x87::abs(wide(store(centre))))) centre=wide(0);
    return store(mul(centre,wide(range)));
}
// ELF 08247329..0824733A, 08247365..0824739F, 08247464..0824749E.
inline float interpolate(float first,float second,float fraction)
{ return store(add(mul(sub(wide(second),wide(first)),wide(fraction)),wide(first))); }
// ELF 0824785B..0824786D / 0824A1FB..0824A209: no time-difference spill.
inline float yawRate(float first,float second,Real milliseconds)
{ return store(div(sub(wide(second),wide(first)),div(milliseconds,wide(1000)))); }
// ELF 08247955..082479F3: fraction spills; seconds and speed products remain live.
inline Vec3 extrapolate(const Vec3& position,const Vec3& speed,Real elapsed,Real span)
{
    const Real seconds=div(span,wide(1000));
    const float fraction=store(div(elapsed,span));
    return {store(add(mul(mul(wide(speed.x),seconds),wide(fraction)),wide(position.x))),
        store(add(mul(mul(wide(speed.y),seconds),wide(fraction)),wide(position.y))),
        store(add(mul(mul(wide(speed.z),seconds),wide(fraction)),wide(position.z)))};
}
} } }
#endif
