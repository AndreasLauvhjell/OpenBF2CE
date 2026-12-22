// [CHOSEN, not recovered] Personal mod: the bot jet flight switches shared by the dedicated server image
// (console side, Game/Main/OpenBF2AiBotPlaneConsole.cpp) and the AIDLL (BBPFire3d.cpp, PlaneControl.cpp,
// and for the ground-target kinds BBFire3d.cpp and BAPCConBombPrecision3d.cpp).
//
// The server publishes one OpenBF2AiBotPlaneSettings in the class manager under
// kOpenBF2AiBotPlaneSettingsName the first time any openbf2.sv.ai.bot.plane* flight switch of this block
// is set. Until then the AIDLL finds no singleton and every bot jet flies vanilla. The block is a plain
// struct with no virtual functions, written by the console and read by the AIDLL in the same process.
//
// Adding a switch: append a Kind before kKindCount, give it a global default in the console file's
// makeDefaults() and add its three console properties there. Existing kinds keep their positions.

#ifndef AI_AIINTERFACE_OPENBF2AIBOTPLANESETTINGS_H
#define AI_AIINTERFACE_OPENBF2AIBOTPLANESETTINGS_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the bot jet flight settings block.
static const char* const kOpenBF2AiBotPlaneSettingsName = "OpenBF2AiBotPlaneSettings";

/// Flight switch values per scope: index 0 is the global value, 1 and 2 the .t1 / .t2 overrides.
/// A negative team value means "use the global value".
struct OpenBF2AiBotPlaneSettings
{
    enum Kind
    {
        kReturnCentre = 0,   // planeReturnCentre: 0 = vanilla return point, 1 = real combat-area centre
        kLookAheadTime,      // planeLookAheadTime: 0 = vanilla 100 m terrain probe, > 0 = seconds of velocity
        kLevelOnPullUp,      // planeLevelOnPullUp: 0 = vanilla, 1 = wanted bank scaled by 1 - altitudeFactor
        kBreakOffTime,       // planeBreakOffTime: 0 = off, > 0 = break off an air attack at closingSpeed * T metres
        kBreakOffDist,       // planeBreakOffDist: 0 = off, > 0 = minimum break-off distance (metres)
        kBreakOffHold,       // planeBreakOffHold: longest break-off (seconds); inert while both above are 0
        // Jet ground-target selection (BBFire3d::updateUrgencyWithTarget; jets against non-air targets only)
        kTargetCrowd,        // planeTargetCrowd: 0 = off, w > 0 = score x (1 + w x max(net - 1, 0))
        kTargetCrowdRadius,  // planeTargetCrowdRadius: metres around the target (and the bomb impact point)
        kTargetCrowdLos,     // planeTargetCrowdLos: 0 = off, 1 = an enemy counts only with a clear line to the target
        kTargetFriendlyVeto, // planeTargetFriendlyVeto: 0 = off, 1 = no target and no bomb drop next to friends
        kTargetShare,        // planeTargetShare: 0 = off, k > 0 = score / (1 + k x other team jets on that target)
        kTargetFlag,         // planeTargetFlag: 0 = off, f > 0 = score x (1 + f) near a frontline control point
        kTargetFlagRadius,   // planeTargetFlagRadius: metres (XZ) from a frontline control point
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

#endif // AI_AIINTERFACE_OPENBF2AIBOTPLANESETTINGS_H
