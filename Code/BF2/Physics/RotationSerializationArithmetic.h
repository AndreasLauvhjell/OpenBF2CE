// [INFERRED] Shared placement for dedicated rotational-template serialization tests.
#pragma once
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace rotation_serialization_arithmetic {
using namespace bf2x87;
// ELF 081ED56B..081ED58F and 081ED5B9..081ED66F: JB emits unordered differences too.
inline bool scalar(float value)
{ return !greaterEqual(wide(0.00000011920929f),bf2x87::abs(sub(wide(value),wide(0)))); }
inline bool pair(float x,float y)
{
    const Real a=bf2x87::abs(sub(wide(x),wide(0)));
    const Real b=bf2x87::abs(sub(wide(y),wide(0)));
    return !greaterEqual(wide(0.00000011920929f),add(b,a));
}
} } } }
#endif
