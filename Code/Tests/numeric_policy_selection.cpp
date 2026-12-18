// [TEMP] [CHOSEN, not recovered] Content-free checks of the owner's numeric selection policy.
#include "../BF2/Platform/X87Compat.h"
#include <type_traits>

#if defined(_MSC_VER) && !defined(_M_IX86) && !DEDICATED
#if defined(BF2X87_CLIENT_EXACT_EXTENDED)
#ifdef BF2_NATIVE_X87
#error MSVC extended opt-in must retain the legacy adapter selection
#endif
#elif !defined(BF2_TEST_SOFT_EXTENDED) && !defined(BF2_NATIVE_X87)
#error MSVC native clients must select portable adapters through BuildConfig.h
#endif
#endif

#if defined(BF2_TEST_CLIENT_FLOAT) \
    || ((!defined(_MSC_VER) || !defined(_M_IX86)) && !DEDICATED \
        && !defined(BF2_TEST_SOFT_EXTENDED) && !defined(BF2X87_CLIENT_EXACT_EXTENDED))
#ifndef BF2X87_CLIENT_FLOAT
#error clients except MSVC x86 must select binary32
#endif
static_assert(std::is_same<bf2x87::Real, float>::value, "client arithmetic is binary32");
static_assert(std::is_same<bf2x87::Operand, double>::value, "exact loads use binary64 operands");
#if defined(BF2X87_NATIVE_EXTENDED) || defined(BF2X87_SOFT_EXTENDED)
#error binary32 must not also select extended arithmetic
#endif
#else
#ifdef BF2X87_CLIENT_FLOAT
#error legacy MSVC x86, dedicated/AI and extended opt-in must retain their selection
#endif
#if defined(_MSC_VER) && !defined(BF2X87_SOFT_EXTENDED)
static_assert(std::is_same<bf2x87::Real, long double>::value, "legacy MSVC selection");
static_assert(std::numeric_limits<bf2x87::Real>::digits == 53, "MSVC has binary64 long double");
#elif defined(BF2X87_SOFT_EXTENDED)
static_assert(std::is_same<bf2x87::Real, bf2x87::ExtendedFloat>::value, "software x87 precision");
#else
static_assert(std::numeric_limits<bf2x87::Real>::digits == 64, "native/software x87 precision");
#endif
#endif

int main()
{
    using namespace bf2x87;
    volatile float large = 16777216.0f;
    const Real sum = add(wideExact(large), wideExact(1));
    const Real residual = sub(sum, wideExact(large));
#if defined(BF2X87_CLIENT_FLOAT)
    if (residual != 0 || mul(add(large, 1), 2) != 33554432.0f)
        return 1;
#else
    if (residual != 1)
        return 1;
#endif
    std::puts("numeric policy selection and rounding: passed");
}
