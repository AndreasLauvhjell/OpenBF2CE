// [INFERRED] Placement for native dedicated control-point wire expressions.
#pragma once
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace control_point_state_arithmetic {
using namespace bf2x87;
// ELF 0823152C..08231598 / 0823159D..08231609: live clamps and scaling;
// FISTP uses a temporary truncating control word and a signed 64-bit destination.
inline unsigned pack(float value)
{
    Real t=mul(add(div(wide(value),wide(1.25f)),wide(1)),wide(0.5f));
    if (greater(wide(0),t)) t=wide(0);
    else if (greater(t,wide(1))) t=wide(1);
    return static_cast<unsigned>(toInt64Truncate(mul(t,wide(65535))));
}
// ELF 08231FAB..08231FFB / 0823203A..0823208E. The second channel
// tests a float copy; the first tests the live signed expression.
inline float unpack(unsigned q,bool storedMagnitude)
{
    const float t=store(div(wide(static_cast<std::uint64_t>(q)),wide(65535.0)));
    Real value=sub(add(wide(t),wide(t)),wide(1));
    const Real magnitude=bf2x87::abs(storedMagnitude ? wide(store(value)) : value);
    if (greaterEqual(wide(3.0518044e-05f),magnitude)) value=wide(0);
    return store(mul(value,wide(1.25f)));
}
} } }
#endif
