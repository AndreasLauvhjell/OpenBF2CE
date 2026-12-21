// [CHOSEN, not recovered] openbf2.replay.skipUnnetworked (default on).
//
// A bundle without a network component (the vehicle camera mounts) carries no server state, so the
// client's prediction replay cannot correct it: it only turns it again for a tick it already
// simulated. The number of replays is rate x input delay, so the cost and the extra turning grow with
// the square of the rate. Above 120 Hz such a bundle is therefore stepped once per real tick and not in
// replays. Up to 120 Hz (confirmed in play) the P18 scaled replay stays. 0 = scaled replay at every rate.
#ifndef CORE_REPLAYBUNDLESETTINGS_H
#define CORE_REPLAYBUNDLESETTINGS_H

#include "SimulationTickRate.h"

namespace dice {
namespace hfe {
namespace replay_bundle_settings {

inline bool& skipFlag()
{
    static bool on = true;
    return on;
}
inline bool skipUnnetworked()           { return skipFlag(); }
inline void setSkipUnnetworked(bool on) { skipFlag() = on; }

// True when a replay step of a bundle without a network component must be skipped.
inline bool skipReplayStep()
{
    return skipFlag() && tickrate::ticksPerSecond() > 120;
}

} // namespace replay_bundle_settings
} // namespace hfe
} // namespace dice

#endif // CORE_REPLAYBUNDLESETTINGS_H
