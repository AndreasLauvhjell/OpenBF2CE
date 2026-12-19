// Native dedicated input quantization, including the live return to setAxis.
#pragma once
#include "../../Platform/X87Compat.h"
namespace dice { namespace hfe {
// [CHOSEN, not recovered] Native carrier for the ELF's unspilled ST0 return.
#if DEDICATED && !defined(_MSC_VER)
using ActionAxisResult=bf2x87::Real;
#else
using ActionAxisResult=float;
#endif
} }
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace action_arithmetic {
using namespace bf2x87;
// ELF 08087E80..08087ECE: clamp before the float store and SSE truncation.
inline Real quantize(float value, float stepsPerUnit = 100.0f)
{
    Real scaled=mul(wide(value),wide(stepsPerUnit));
    if (greater(scaled,wide(32767))) scaled=wide(32767);
    else if (greater(wide(-32767),scaled)) scaled=wide(-32767);
    const int integerValue=toIntTruncate(wide(store(scaled)));
    const short word=static_cast<short>(integerValue);
    return div(wide(word),wide(stepsPerUnit));
}
// ELF 08087F38..08087F53: no float store between the quotient and multiply.
inline short encodeQuantized(Real quotient, float stepsPerUnit = 100.0f)
{
    return static_cast<short>(toIntTruncate(wide(store(mul(quotient,wide(stepsPerUnit))))));
}
} } }
#endif
