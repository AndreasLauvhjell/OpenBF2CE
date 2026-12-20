// [INFERRED] Placement of the dedicated normal-vector codec's live expressions.
#pragma once
#include "../Math/Vec3.h"
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace io { namespace normal_vector_arithmetic {
using namespace bf2x87;
// ELF 08430ED6..08430F84 / 08430FA6..08431056. The mask and the low
// word of FISTPLL are zero-extended before FILDLL. Only the quotient spills.
inline float shrinkAngle(Real radians, int bits)
{
    Real value = div(radians, wide(3.1415927410125732f));
    if (quietGreater(wide(-1), value)) value = wide(-1);
    else if (quietGreater(value, wide(1))) value = wide(1);
    value = mul(add(value, wide(1)), wide(0.5f));
    if (quietGreater(wide(0), value)) value = wide(0);
    else if (quietGreater(value, wide(1))) value = wide(1);
    const std::uint32_t mask = bits == 32 ? 0xffffffffU : (1U << (unsigned(bits) & 31)) - 1U;
    const std::uint32_t integer = static_cast<std::uint32_t>(toInt64Truncate(mul(value, wide(mask))));
    const float quotient = store(div(wide(integer), wide(mask)));
    return store(mul(sub(add(wide(quotient), wide(quotient)), wide(1)), wide(3.1415927410125732f)));
}
// ELF 08430DF1..08430E45 / 08431059..084310AF. Each elevation sine
// spills before the azimuth call; the latter stays live through its product.
inline Vec3 decode(float azimuth, float elevation)
{
    const float firstSine = libSinfStored(elevation); // ELF calls 08430DF1 / 08431059
    const float x = store(mul(libCosf(azimuth), wide(firstSine))); // ELF calls 08430DFF / 08431069
    const float secondSine = libSinfStored(elevation); // ELF calls 08430E10 / 0843107A
    const float y = store(mul(libSinf(azimuth), wide(secondSine))); // ELF calls 08430E20 / 0843108A
    const float z = libCosfStored(elevation); // ELF calls 08430E31 / 0843109B
    return {x, y, z};
}
} } } }
#endif
