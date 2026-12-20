// Stored elapsed time and ordered decisions after a bot plan executes.
#ifndef BF2_AI_PLANCOMPLETIONARITHMETIC_H
#define BF2_AI_PLANCOMPLETIONARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace plan_completion_arithmetic {

// ELF 00189292..001892B3: two double stores precede the ordered one-second test.
inline bool friendsInLineRecent(double now,double previous)
{
    const double elapsed=bf2x87::storeDouble(bf2x87::wide(now)-bf2x87::wide(previous));
    return elapsed<1.0;
}

}}}}
#endif
#endif
