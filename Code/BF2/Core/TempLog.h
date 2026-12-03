// [TEMP] [CHOSEN, not recovered] One switch for every [TEMP] test log: console openbf2.sv.debug.log
// 0/1 (dedicated server, default 1). It silences logs at run time, for example to see whether
// logging costs frame rate. Other work trees carry a larger copy of this header with the same names;
// when branches are combined, keep the larger one.
// [RETIRE-WHEN: bot-commander-verified] test tree only.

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
