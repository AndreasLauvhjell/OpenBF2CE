// [INFERRED] Shared placement for the dedicated ELF's phase and timing expressions.
#pragma once
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace tick_arithmetic {
using namespace bf2x87;
// ELF 081DC1E5..081DC203: compare the live phase before its float store.
inline Real cameraPhase(float previous, float dt, float impulseSpeed, float speed)
{ return add(mul(mul(wide(dt), wide(impulseSpeed)), wide(speed)), wide(previous)); }
// ELF 0818F9B3..0818F9C9: retain the subtraction through multiplication by zero.
inline float spawnDelay(float minimum, float maximum)
{ return store(add(mul(sub(wide(maximum), wide(minimum)), wide(0)), wide(minimum))); }
} } }
#endif
