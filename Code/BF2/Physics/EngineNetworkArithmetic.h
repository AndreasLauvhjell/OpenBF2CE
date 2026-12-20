// [INFERRED] Placement for native dedicated engine replication expressions.
#pragma once
#include "SoldierNetworkArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace engine_network_arithmetic {
using namespace bf2x87;
// ELF 08234377..08234393 / 08235032..0823504E: FCMOVBE also selects
// the maximum endpoint on an unordered comparison.
inline float range(float minimum,float maximum)
{
    const Real low=bf2x87::abs(wide(minimum)),high=bf2x87::abs(wide(maximum));
    return store(greater(low,high) ? low : high);
}
// ELF 0823439D..08234400 and repeated channels: scale stays live.
inline unsigned pack(float value,Real scale,unsigned maximum)
{ return soldier_network_arithmetic::pack(mul(add(div(wide(value),scale),wide(1)),wide(.5f)),maximum); }
// ELF 08235D69..08235D97 / 08235CA4..08235CD2 / 08235BCC..08235C15:
// the receive scale spills before readBits, the quotient spills after it;
// forward/lateral magnitudes remain live, the other magnitudes spill.
inline float unpack(unsigned value,unsigned maximum,float scale,bool storedMagnitude)
{
    const float fraction=soldier_network_arithmetic::ratio(value,maximum);
    Real centre=sub(add(wide(fraction),wide(fraction)),wide(1));
    const Real magnitude=bf2x87::abs(storedMagnitude ? wide(store(centre)) : centre);
    const Real threshold=wide(maximum==65535 ? 3.0518044e-05f : .00048840052f);
    if (greaterEqual(threshold,magnitude)) centre=wide(0);
    return store(mul(centre,wide(scale)));
}
// ELF 082354AE..08235538 / 082356AE..0823574A: stored span and
// quotient, live product/add, sign flip before the final float store.
inline float rpm(unsigned value,float lower,float span,bool negative)
{
    Real result=add(mul(wide(soldier_network_arithmetic::ratio(value,65535)),wide(span)),wide(lower));
    if (negative) result=-result;
    return store(result);
}
} } }
#endif
