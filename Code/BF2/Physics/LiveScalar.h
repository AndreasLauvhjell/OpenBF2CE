// [CHOSEN, not recovered] Native carrier for nonvirtual ELF ST0 results.
// Client and MSVC declarations retain binary32; native dedicated consumers keep
// the result extended until the store observed in the original caller.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "../Platform/X87Compat.h"
#endif
namespace dice { namespace hfe { namespace world {
#if DEDICATED && !defined(_MSC_VER)
using LiveScalar = bf2x87::Real;
#else
using LiveScalar = float;
#endif
} } }
