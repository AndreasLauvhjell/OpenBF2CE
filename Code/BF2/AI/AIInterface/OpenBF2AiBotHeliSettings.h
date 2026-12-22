// [CHOSEN, not recovered] Personal mod: the bot helicopter flight switches shared by the dedicated server
// image (console side, Game/Main/OpenBF2AiBotHeliConsole.cpp) and the AIDLL (HeliControl.cpp).
//
// The server publishes one OpenBF2AiBotHeliSettings in the class manager under
// kOpenBF2AiBotHeliSettingsName the first time any openbf2.sv.ai.bot.heli* switch is set. Until then the
// AIDLL finds no singleton and every bot helicopter uses the retail statics of HeliControl::moveToPoint.
// The block is a plain struct with no virtual functions, written by the console and read by the AIDLL in
// the same process. Every global default equals the retail value it replaces, so a published block with
// untouched switches flies exactly like retail.
//
// Adding a switch: append a Kind before kKindCount, give it a global default in the console file's
// makeDefaults() and add its three console properties there. Existing kinds keep their positions.

#ifndef AI_AIINTERFACE_OPENBF2AIBOTHELISETTINGS_H
#define AI_AIINTERFACE_OPENBF2AIBOTHELISETTINGS_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the bot helicopter flight settings block.
static const char* const kOpenBF2AiBotHeliSettingsName = "OpenBF2AiBotHeliSettings";

/// Helicopter switch values per scope: index 0 is the global value, 1 and 2 the .t1 / .t2 overrides.
/// A negative team value means "use the global value".
struct OpenBF2AiBotHeliSettings
{
    enum Kind
    {
        kClimbSpeedCut = 0,  // heliClimbSpeedCut: retail 0.9 (moveToPoint altitudeFactorTweak)
        kTurnSlowAngle,      // heliTurnSlowAngle: retail 45 degrees (turn error that triggers the slow-down)
        kTurnSlowSpeed,      // heliTurnSlowSpeed: retail 5 m/s (forward speed limit while turning)
        kMaxSpeed,           // heliMaxSpeed: retail 35 m/s (moveToPoint maxSpeed)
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

#endif // AI_AIINTERFACE_OPENBF2AIBOTHELISETTINGS_H
