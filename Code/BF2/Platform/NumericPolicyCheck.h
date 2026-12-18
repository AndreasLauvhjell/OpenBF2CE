// [CHOSEN, not recovered] Check the native MSVC build contract before adapter include guards.
#ifndef BF2_PLATFORM_NUMERICPOLICYCHECK_H
#define BF2_PLATFORM_NUMERICPOLICYCHECK_H

// This header must not include BuildConfig.h: doing so would hide a missing forced include.
// Keep it independent of BF2_NATIVE_X87, which is established by that forced include.
#if defined(_MSC_VER) && !defined(_M_IX86)
#if !defined(CORE_BUILDCONFIG_H)
#error "MSVC non-x86 numeric translation units must force-include Core/BuildConfig.h"
#endif
#if defined(DEDICATED) && !DEDICATED
#if !defined(BF2X87_CLIENT_EXACT_EXTENDED) && !defined(BF2_TEST_SOFT_EXTENDED) \
    && !defined(BF2_NATIVE_X87)
#error "MSVC native clients require BF2_NATIVE_X87; force-include Core/BuildConfig.h"
#elif defined(BF2X87_CLIENT_EXACT_EXTENDED) && defined(BF2_NATIVE_X87)
#error "MSVC extended opt-in must not enable BF2_NATIVE_X87 portable adapters"
#endif
#endif
#endif

#endif
