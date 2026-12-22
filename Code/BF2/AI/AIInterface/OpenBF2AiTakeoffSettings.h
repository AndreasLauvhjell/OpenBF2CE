// [CHOSEN, not recovered] Personal mod: the jet take-off switches shared by the dedicated server image
// (console side, Game/Main/OpenBF2AiTakeoffConsole.cpp) and the AIDLL (PlaneControl.cpp).
//
// The server publishes one OpenBF2AiTakeoffSettings in the class manager under
// kOpenBF2AiTakeoffSettingsName the first time any openbf2.sv.ai.bot.planeTakeoff* switch is set. Until
// then the AIDLL finds no singleton and every bot flies the vanilla take-off. The block is a plain
// struct with no virtual functions, written by the console and read by the AIDLL in the same process.

#ifndef AI_AIINTERFACE_OPENBF2AITAKEOFFSETTINGS_H
#define AI_AIINTERFACE_OPENBF2AITAKEOFFSETTINGS_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the take-off settings block.
static const char* const kOpenBF2AiTakeoffSettingsName = "OpenBF2AiTakeoffSettings";

/// Take-off switch values per scope: index 0 is the global value, 1 and 2 the .t1 / .t2 overrides.
/// A negative team value means "use the global value".
struct OpenBF2AiTakeoffSettings
{
    enum Kind
    {
        kMode = 0,        // planeTakeoff: 0 = vanilla, 1 = take-off phase (straight roll, rotate, climb)
        kRotateSpeed,     // planeTakeoffRotateSpeed: fraction of max speed where the pull-up starts
        kRotateRamp,      // planeTakeoffRotateRamp: extra fraction of max speed over which it reaches full climb
        kClimbAngle,      // planeTakeoffClimbAngle: wanted nose angle in degrees during the climb
        kHeight,          // planeTakeoffHeight: altitude in metres where the normal AI takes over
        kSteerGain,       // planeTakeoffSteerGain: rudder per unit of heading error (sine)
        kSteerDamping,    // planeTakeoffSteerDamping: seconds of yaw rate looked ahead by the rudder
        kPitchGain,       // planeTakeoffPitchGain: stick per unit of nose-angle error (sine)
        kTimeout,         // planeTakeoffTimeout: seconds before an unfinished take-off is logged as timeout (log only)
        kBoostDelay,      // planeTakeoffBoostDelay: seconds after the first take-off tick before the afterburner starts
        kBoostTime,       // planeTakeoffBoostTime: seconds of afterburner (PISprint) during the take-off; 0 = none
        kHeightRef,       // planeTakeoffHeightRef: 0 = planeTakeoffHeight above the aerial grid, 1 = above the start height
        kLog,             // planeTakeoffLog: 1 = write the [AI takeoff] lines to stderr (default 0, logging only)
        kKindCount
    };

    float values[kKindCount][3];

    /// The value the given side uses (side 1 or 2 reads its team override when that is not negative).
    float effective(int kind, int side) const
    {
        if (side == 1 || side == 2)
        {
            const float team = values[kind][side];
            if (!(team < 0.0f))
                return team;
        }
        return values[kind][0];
    }
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AITAKEOFFSETTINGS_H
