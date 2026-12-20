// [CHOSEN, not recovered] Native carrier for an unspilled dedicated x87 return.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace io { using UpdateInterval=bf2x87::Real; } } }
#else
namespace dice { namespace hfe { namespace io { using UpdateInterval=float; } } }
#endif
