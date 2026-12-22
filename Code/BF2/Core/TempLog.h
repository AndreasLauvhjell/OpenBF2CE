// [TEMP] [CHOSEN, not recovered] One switch for every [TEMP] test log in this tree: console
// openbf2.debug.log 0/1 (client and dedicated server, default 1). A log still needs its own
// environment variable (BF2_LOG_VEHICLE / BF2_LOG_INTERP / BF2_NET_TRACE, set by the test bats);
// this switch can silence all of them at run time, e.g. to see whether logging costs frame rate.
// [RETIRE-WHEN: vehicle-tickrate-verified] test tree only, never committed.

#ifndef CORE_TEMPLOG_H
#define CORE_TEMPLOG_H

#include <cstdlib>

namespace dice {
namespace hfe {
namespace templog {

// The global test-log switch. Default OFF. The environment variable BF2_LOG_ALL=1 turns it on at start
// (the 003 test bats set it); the console switches openbf2.debug.log / openbf2.sv.debug.log change it live.
// A per-feature log also needs its own BF2_LOG_* variable, so with the global switch off nothing is written.
inline bool logAllRequested()
{
    static const bool requested = []() {
        const char* const value = std::getenv("BF2_LOG_ALL");
        return value != nullptr && value[0] != 0 && value[0] != '0';
    }();
    return requested;
}

inline bool& enabledFlag()
{
    static bool enabled = logAllRequested();
    return enabled;
}
inline bool enabled()             { return enabledFlag(); }
inline void setEnabled(bool on)   { enabledFlag() = on; }

} // namespace templog
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPLOG_H
