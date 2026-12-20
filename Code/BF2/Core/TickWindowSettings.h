// [CHOSEN, not recovered] openbf2.sv.tickrate.fixes <0|1> (default 1).
//
// Retail counts a few things per 30 Hz tick: the barbed wire damage (0.5 per contact tick) and some windows given
// as a number of ticks. 1: the damage and the windows keep the same amount and the same time at every tick rate.
// 0: the retail numbers (4x the damage and a quarter of the time at 120 Hz), kept for comparison. No difference at
// 30 Hz. A client that joins a server keeps its own default 1.

#ifndef CORE_TICKWINDOWSETTINGS_H
#define CORE_TICKWINDOWSETTINGS_H

#include "SimulationTickRate.h"

namespace dice {
namespace hfe {
namespace tick_window_settings {

inline bool& fixesFlag()
{
    static bool on = true;
    return on;
}

inline bool fixes()           { return fixesFlag(); }
inline void setFixes(bool on) { fixesFlag() = on; }

/// A retail window of ticks at the running tick rate.
inline int window(int retailTicks)
{
    return fixes() ? tickrate::scaledRetailTicks(retailTicks) : retailTicks;
}

/// The factor on a retail per-tick amount.
inline float amountFactor()
{
    return fixes() ? tickrate::retailTickScale() : 1.0f;
}

} // namespace tick_window_settings
} // namespace hfe
} // namespace dice

#endif // CORE_TICKWINDOWSETTINGS_H
