// [CHOSEN, not recovered] Bot behaviour switches at a higher tick rate (openbf2.sv.bot.*).
//
// The AI runs once per simulation tick, and the retail bot is tuned for 30 ticks per second. At
// 60/120/240 Hz five parts of a bot can either follow the tick rate (value 1: it runs per tick, so it is
// faster or finer) or stay at the 30 Hz level (value 0). With all five at 0 a bot behaves like the
// vanilla 30 Hz bot at every tick rate. At 30 Hz every switch makes no difference.
//
//   openbf2.sv.bot.decisionsFollowTickrate     default 1  how often a bot thinks, plans and senses
//   openbf2.sv.bot.lookTurnFollowsTickrate     default 0  turn speed of the bot's aim
//   openbf2.sv.bot.aimDerivativeFollowsTickrate default 0 damping of the aim controller
//   openbf2.sv.bot.pitchAverageFollowsTickrate default 0  length of the pitch averaging window
//   openbf2.sv.bot.turnSpreadFollowsTickrate   default 0  weapon spread added while the bot turns

#ifndef CORE_BOTSKILLSETTINGS_H
#define CORE_BOTSKILLSETTINGS_H

#include <string>
#include "SimulationTickRate.h"

namespace dice {
namespace hfe {
namespace bot_skill_settings {

inline bool& decisionsFlag()       { static bool on = true;  return on; }
inline bool& lookTurnFlag()        { static bool on = false; return on; }
inline bool& aimDerivativeFlag()   { static bool on = false; return on; }
inline bool& pitchAverageFlag()    { static bool on = false; return on; }
inline bool& turnSpreadFlag()      { static bool on = false; return on; }

inline bool decisionsFollow()       { return decisionsFlag(); }
inline bool lookTurnFollows()       { return lookTurnFlag(); }
inline bool aimDerivativeFollows()  { return aimDerivativeFlag(); }
inline bool pitchAverageFollows()   { return pitchAverageFlag(); }
inline bool turnSpreadFollows()     { return turnSpreadFlag(); }

inline void setDecisionsFollow(bool on)      { decisionsFlag() = on; }
inline void setLookTurnFollows(bool on)      { lookTurnFlag() = on; }
inline void setAimDerivativeFollows(bool on) { aimDerivativeFlag() = on; }
inline void setPitchAverageFollows(bool on)  { pitchAverageFlag() = on; }
inline void setTurnSpreadFollows(bool on)    { turnSpreadFlag() = on; }

/// Ticks per bot AI run: the AI runs once per this many ticks. 1 when decisions follow the tick
/// rate or at 30 Hz; rate / 30 otherwise (the bot AI then runs at 30 runs per second).
inline int aiStride()
{
    return decisionsFollow() ? 1 : tickrate::ticksPerSecond() / tickrate::kRetailTicksPerSecond;
}

/// Set by BotManager while an AI run that spans several ticks is executing: the time step the AI sees.
inline int& runStrideRef() { static int stride = 1; return stride; }
inline int runStride()     { return runStrideRef(); }

/// RAII scope: during a gated AI run the AI time step is stride ticks long.
struct RunScope
{
    explicit RunScope(int stride) { runStrideRef() = stride; }
    ~RunScope()                   { runStrideRef() = 1; }
};

/// Factor on a per-tick amount that a bot writes every tick (turn speed, turn spread): 30 / rate
/// when the switch is 0, 1.0f when it is 1 or at 30 Hz.
inline float perTickFactor(bool follows)
{
    return follows ? 1.0f : tickrate::retailTickScale();
}

/// AI runs per pitch sample: the pitch history keeps one sample per retail 30 Hz step (0.33 s window).
/// 1 at 30 Hz, when the switch is 1, or when the AI itself already runs at 30 runs per second.
inline int pitchSampleEvery()
{
    if (pitchAverageFollows())
        return 1;
    const int perStep = tickrate::ticksPerSecond() / tickrate::kRetailTicksPerSecond;
    const int every = perStep / aiStride();
    return every > 1 ? every : 1;
}

inline std::string helpText()
{
    return
        "openbf2.sv.bot.*FollowTickrate: 1 = this bot part follows the tick rate (finer or faster at 120/240 Hz); "
        "0 = it stays at the 30 Hz level. All five at 0 = vanilla 30 Hz bots at any tick rate. No effect at 30 Hz. "
        "decisionsFollowTickrate (default 1): how often bots think, plan, sense and run their action plans; 0 = as often per second as at 30 Hz. "
        "lookTurnFollowsTickrate (default 0): turn speed of the bot aim; 1 = a bot turns faster at 120/240 Hz, 0 = same degrees per second as at 30 Hz. "
        "aimDerivativeFollowsTickrate (default 0): damping of the aim controller; 1 = weaker damping at 120/240 Hz, 0 = same as at 30 Hz. "
        "pitchAverageFollowsTickrate (default 0): window of the pitch average in the turret aim; 1 = window shrinks with the rate, 0 = same 0.33 s as at 30 Hz. "
        "turnSpreadFollowsTickrate (default 0): weapon spread a bot gets while it turns; 1 = more spread per second at 120/240 Hz, 0 = same as at 30 Hz.";
}

} // namespace bot_skill_settings
} // namespace hfe
} // namespace dice

#endif // CORE_BOTSKILLSETTINGS_H
