// [CHOSEN, not recovered] Native engine/AI return representation for live x87
// results. All images must select the same type, independent of DEDICATED or
// the client's arithmetic precision policy. Arithmetic stays local to each image;
// conversion to this carrier happens only at the interface return.
// See docs/architecture.md and docs/native-client-numerics.md.
#pragma once
#include <cfloat>
#if !defined(_MSC_VER) && (LDBL_MANT_DIG != 64 || defined(BF2_TEST_SOFT_EXTENDED))
#include "ExtendedFloat.h"
#endif
namespace bf2x87 {
// Timer and altitude retain their dedicated image's existing return conversions:
// native x87 carries the live value; MSVC and software extended use the stored type.
// BF2_TEST_SOFT_EXTENDED and BF2_TEST_CLIENT_FLOAT are build-wide test overrides
// for both images. The per-image arithmetic flags and client opt-in do not select ABI.
template<class Stored>
#if !defined(_MSC_VER) && LDBL_MANT_DIG == 64 \
    && !defined(BF2_TEST_SOFT_EXTENDED) && !defined(BF2_TEST_CLIENT_FLOAT)
using AIInterfaceReturn = long double;
#else
using AIInterfaceReturn = Stored;
#endif

// These interfaces already carry extended results on software-extended hosts.
#if defined(_MSC_VER)
using AIExtendedReturn = float;
#elif LDBL_MANT_DIG == 64 && !defined(BF2_TEST_SOFT_EXTENDED)
using AIExtendedReturn = long double;
#else
using AIExtendedReturn = ExtendedFloat;
#endif
}
