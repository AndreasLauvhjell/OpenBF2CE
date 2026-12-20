// [INFERRED] Placement of the dedicated ELF ground-contact expressions.
#pragma once
#include "../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace ground_contact_arithmetic {
using namespace bf2x87;
// ELF 0831CB12..0831CB28: live terrain height versus (Y - stored radius) + margin.
inline bool close(Real height, float y, float radius, float margin)
{
    return quietGreater(height, add(sub(wide(y), wide(radius)), wide(margin)));
}
// ELF 08219862..08219870: stored terrain height versus the live lower edge.
inline bool explosionTouchesGround(float height, float y, float radius)
{
    return greaterEqual(wide(height), sub(wide(y), wide(radius)));
}
struct RayHeight { float offset, end; };
// ELF 0831CB38..0831CB99: non-popping offset store, then live Y - offset.
inline RayHeight rayHeight(float y, float radius, float margin)
{
    const Real offset = sub(wide(radius), wide(margin));
    return {store(offset), store(sub(wide(y), offset))};
}
} } } }
#endif
