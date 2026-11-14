// [TEMP] [CHOSEN, not recovered] One switch for every [TEMP] test log in this tree: the dedicated
// server console openbf2.sv.debug.log 0/1 (default 1). This branch only has the [TEMP tick] server
// lines, so there is no client switch.
// [RETIRE-WHEN: vehicle-tickrate-verified] test code, drop before release.

#ifndef CORE_TEMPLOG_H
#define CORE_TEMPLOG_H

namespace dice {
namespace hfe {
namespace templog {

inline bool& enabledFlag()
{
    static bool enabled = true;
    return enabled;
}
inline bool enabled()             { return enabledFlag(); }
inline void setEnabled(bool on)   { enabledFlag() = on; }

} // namespace templog
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPLOG_H
