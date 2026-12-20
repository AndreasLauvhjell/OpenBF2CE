// [CHOSEN, not recovered] openbf2.sv.botSkillTickScale <0|1> (default 1).
//
// Bots keep deciding more often at a higher tick rate (the AI runs every tick), but their raw weapon
// skill - how fast and how accurately they aim and how much their aim spreads while they turn - is
// tuned per 30 Hz tick. 1: that skill is the same as at 30 Hz at every tick rate (the aim controller
// derivative, the 10-sample pitch average and the turn spread of a bot are scaled by the tick length).
// 0: the unscaled values, kept for comparison. No difference at 30 Hz.

#ifndef CORE_BOTSKILLSETTINGS_H
#define CORE_BOTSKILLSETTINGS_H

#include "SimulationTickRate.h"

namespace dice {
namespace hfe {
namespace bot_skill_settings {

inline bool& tickScaleFlag()
{
    static bool on = true;
    return on;
}

inline bool tickScale()           { return tickScaleFlag(); }
inline void setTickScale(bool on) { tickScaleFlag() = on; }

/// True when the bot skill must be converted: switch on and not at 30 Hz.
inline bool active()
{
    return tickScale() && !tickrate::isRetailRate();
}

/// The factor on a per-tick bot amount tuned at 30 Hz: 30 / rate (1.0f at 30 Hz or with the switch off).
inline float amountFactor()
{
    return active() ? tickrate::retailTickScale() : 1.0f;
}

/// Ticks per retail sample: the pitch history takes one sample per this many calls (1 at 30 Hz or off).
inline int sampleEvery()
{
    return active() ? tickrate::ticksPerSecond() / tickrate::kRetailTicksPerSecond : 1;
}

} // namespace bot_skill_settings
} // namespace hfe
} // namespace dice

#endif // CORE_BOTSKILLSETTINGS_H
