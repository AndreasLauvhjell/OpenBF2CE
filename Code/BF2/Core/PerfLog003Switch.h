// [TEMP] [CHOSEN, not recovered] The on/off switch of the 003 general performance log (Core/PerfLog003.h), kept in
// its own header without <windows.h> so the console file can include it. openbf2.debug.perfLog 0|1; default 0
// (follows the global switch BF2_LOG_ALL=1), BF2_PERF003=0 starts it off. [RETIRE-WHEN: 003-perf-baseline-collected]

#ifndef CORE_PERFLOG003SWITCH_H
#define CORE_PERFLOG003SWITCH_H

#include <cstdlib>

#include "TempLog.h"   // global test-log switch (BF2_LOG_ALL)

namespace dice {
namespace hfe {
namespace perflog003 {

inline bool& switchFlag()
{
    static bool on = ::dice::hfe::templog::logAllRequested()
                     && !(std::getenv("BF2_PERF003") && std::getenv("BF2_PERF003")[0] == '0');
    return on;
}

inline bool get()
{
    return switchFlag();
}

inline void set(bool value)
{
    switchFlag() = value;
}

} } }

#endif
