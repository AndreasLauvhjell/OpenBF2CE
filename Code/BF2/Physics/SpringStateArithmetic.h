// [INFERRED] Placement for the native dedicated spring state codec expressions.
#pragma once
#include "../Platform/X87Compat.h"
#include "../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace spring_state_arithmetic {
using namespace bf2x87;
// ELF 0824C5B8..0824C623: clamp before scaling, truncate to signed 64 bits,
// then send its low sixteen bits. No binary64 intermediate is stored.
inline unsigned pack(float value)
{
    Real t=mul(add(div(wide(value),wide(256)),wide(1)),wide(0.5f));
    if (greater(wide(0),t)) t=wide(0);
    else if (greater(t,wide(1))) t=wide(1);
    return static_cast<unsigned>(toInt64Truncate(mul(t,wide(65535))));
}
// ELF 0824CAA4..0824CB14: unsigned integer loads, binary32 quotient,
// stored magnitude for the deadzone and live signed value for the final product.
inline float unpack(unsigned q)
{
    const float t=store(div(wide(static_cast<std::uint64_t>(q)),wide(65535)));
    Real value=sub(add(wide(t),wide(t)),wide(1));
    const Real magnitude=bf2x87::abs(wide(store(value)));
    if (greaterEqual(wide(3.0518044e-05f),magnitude)) value=wide(0);
    return store(mul(value,wide(256)));
}
// ELF 0824C331..0824C383: X difference spills; Y and Z remain live.
inline bool unchanged(const Vec3& next,const Vec3& previous)
{
    const Real epsilon=wide(0.00000011920929f);
    return greaterEqual(epsilon,bf2x87::abs(wide(store(sub(wide(next.x),wide(previous.x))))))
        && greaterEqual(epsilon,bf2x87::abs(sub(wide(next.y),wide(previous.y))))
        && greaterEqual(epsilon,bf2x87::abs(sub(wide(next.z),wide(previous.z))));
}
} } }
#endif
