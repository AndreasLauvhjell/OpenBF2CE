// [INFERRED] Source placement.

#include "UrgeCurve.h"
#include <iostream>
// Original UCLinear.cpp and UCXInverse.cpp are combined here; both only initialized iostreams.
// static init: ELF 0x226350, 0x2263B0, 0x2263E0
// static init: ELF 0x226530, 0x226590, 0x2265C0

#include <algorithm>            // std::max - see the argument-order note in the header

namespace dice {
namespace hfe {
namespace ai {

// The four destructors. Every one of them is thirty bytes that do exactly one thing: restore the
// vptr to the base's vtable. There is no member to release - the curves hold only floats - so the
// source bodies are empty and these are the compiler's own epilogues.

UrgeCurve::~UrgeCurve()
{
}

UCConstant::~UCConstant()
{
}

UCLinear::~UCLinear()
{
}

UCXInverse::~UCXInverse()
{
}

// UCConstant - , , and , .

UCConstant::UCConstant(float value)
    : m_value(value)
{
}

// `mov eax, [ebp+this]; fld dword ptr [eax+4]; retn` - the stored value, unclamped.
CoordinateScalar UCConstant::calculate(float)
{
    return m_value;
}

// UCLinear - , , and , .

UCLinear::UCLinear(float slope, float offset)
    : m_slope(slope)
    , m_offset(offset)
{
}

// Evaluates the linear curve and clamps the result at zero.
CoordinateScalar UCLinear::calculate(float x)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 00226320: zero <= result or unordered selects the live result.
    const bf2x87::Real result = bf2x87::wide(m_slope) * bf2x87::wide(x) + bf2x87::wide(m_offset);
    return static_cast<CoordinateScalar>(result < bf2x87::wide(0) ? bf2x87::wide(0) : result);
#else
    return std::max(m_slope * x + m_offset, 0.0f);
#endif
}

// UCXInverse - , , and , .

UCXInverse::UCXInverse(float numerator, float offset, float slope, float bias)
    : m_numerator(numerator)
    , m_offset(offset)
    , m_slope(slope)
    , m_bias(bias)
{
}

// Evaluates the inverse curve and clamps the result at zero.
CoordinateScalar UCXInverse::calculate(float x)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 00226500: no store between multiply, add, reciprocal divide and bias.
    const bf2x87::Real result = bf2x87::wide(m_numerator)
        / (bf2x87::wide(m_slope) * bf2x87::wide(x) + bf2x87::wide(m_offset))
        + bf2x87::wide(m_bias);
    return static_cast<CoordinateScalar>(result < bf2x87::wide(0) ? bf2x87::wide(0) : result);
#else
    return std::max(m_numerator / (m_slope * x + m_offset) + m_bias, 0.0f);
#endif
}

} // namespace ai
} // namespace hfe
} // namespace dice
