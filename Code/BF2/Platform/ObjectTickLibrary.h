// Exact library operations used by the dedicated object-update paths.
#ifndef BF2_PLATFORM_OBJECTTICKLIBRARY_H
#define BF2_PLATFORM_OBJECTTICKLIBRARY_H
#include "X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace bf2x87 {
// ELF 083D2479..083D24A9: unsigned counter loads, two binary64 stores,
// then a live extended quotient. Its caller stores float at 083F2421.
inline BF2_X87_LIBRARY_RESULT wallClockQuotient(unsigned long long elapsed,unsigned long long frequency)
{
    const double numerator=storeDouble(wide(elapsed));
    const double denominator=storeDouble(wide(frequency));
    return BF2_X87_LIBRARY_RESULT(div(wide(numerator),wide(denominator)));
}
// [CHOSEN, not recovered] Native carrier boundary for library return values.
// A binary64 ceil result is integral and exactly representable at that width.
// ELF callers 08219F7A/08219FBA then store ST0 as binary32 using x87 rounding.
inline BF2_X87_LIBRARY_RESULT libCeil(double argument)
{
#if defined(BF2X87_SOFT_EXTENDED)
    const Real result=wide(std::ceil(argument));
#else
    const volatile Real result=wide(std::ceil(argument));
#endif
    return BF2_X87_LIBRARY_RESULT(result);
}
// [CHOSEN, not recovered] Native carrier boundary. A finite remainder of two
// binary32 operands is exactly representable in binary32. Keep its carrier live
// for the consuming products at ELF 083F2429..083F2441 (call 083F2424).
inline BF2_X87_LIBRARY_RESULT libFmodf(float numerator,float denominator)
{ return BF2_X87_LIBRARY_RESULT(wide(::fmodf(numerator,denominator))); }
}
#endif
#endif
