// [TEMP] [CHOSEN, not recovered] The on/off switch of the 003 performance data log (Core/PerfData003.h), in its own
// header so that the console file does not include <windows.h>. openbf2.debug.perfData (client) and
// openbf2.sv.debug.perfData (server), 0|1; default 1, BF2_PERFDATA003=0 starts it off.
// [RETIRE-WHEN: 003-perf-baseline-collected]
#ifndef CORE_PERFDATA003SWITCH_H
#define CORE_PERFDATA003SWITCH_H

#include <cstdlib>

namespace dice {
namespace hfe {
namespace perfdata003 {

inline bool& switchFlag()
{
    static bool on = !(std::getenv("BF2_PERFDATA003") && std::getenv("BF2_PERFDATA003")[0] == '0');
    return on;
}
inline bool get() { return switchFlag(); }
inline void set(bool value) { switchFlag() = value; }

} } }

#endif
