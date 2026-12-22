// [CHOSEN, not recovered] Personal mod: the bot grenade team-kill switches shared by the dedicated
// server image (console side, Game/Main/OpenBF2AiGrenadeConsole.cpp) and the AIDLL
// (BAPConOkToThrowGrenade.cpp, BBFire.cpp, BBPFireInfantery.cpp, Main/AICollisionHandler.cpp).
//
// The server publishes one OpenBF2AiGrenadeSettings in the class manager under
// kOpenBF2AiGrenadeSettingsName the first time any openbf2.sv.ai.bot.grenade* switch is set. Until then
// the AIDLL finds no singleton and every bot uses the vanilla grenade checks. The block is a plain
// struct with no virtual functions, written by the console and read by the AIDLL in the same process.

#ifndef AI_AIINTERFACE_OPENBF2AIGRENADESETTINGS_H
#define AI_AIINTERFACE_OPENBF2AIGRENADESETTINGS_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the grenade settings block.
static const char* const kOpenBF2AiGrenadeSettingsName = "OpenBF2AiGrenadeSettings";

/// Grenade switch values per scope: index 0 is the global value, 1 and 2 the .t1 / .t2 overrides.
/// A negative team value means "use the global value".
struct OpenBF2AiGrenadeSettings
{
    enum Kind
    {
        kFriendlyRadius = 0,   // grenadeFriendlyRadius: metres around the aim point that must be free of
                               // friendly soldiers (vanilla 7)
        kFriendlyHeight,       // grenadeFriendlyHeight: a friendly soldier counts only when its height
                               // differs from the aim point by less than this (vanilla 2.5)
        kFriendlyLead,         // grenadeFriendlyLead: seconds a friendly's current velocity is projected
                               // ahead; that position is checked too (vanilla 0 = current position only)
        kMinRange,             // grenadeMinRange: thrown weapons are not chosen or thrown at an aim point
                               // closer than this many metres (vanilla 0 = vanilla 10 m / 5 m band only)
        kLog,                  // grenadeLog: 1 writes the [AI grenade] lines for this side's bots (default 0,
                               // no lines; logging only, no behaviour change)
        kWarnFriendlies,       // grenadeWarnFriendlies: 1 gives friendly bots near the aim point a grenade
                               // warning when a bot throws (vanilla 0: no warning at the throw)
        kWarnRadius,           // grenadeWarnRadius: metres around the aim point for kWarnFriendlies (12)
        kCheckAllThrows,       // grenadeCheckAllThrows: 1 applies the friendly check (kFriendlyRadius /
                               // Height / Lead, kMinRange) to every hand-grenade throw, not only to
                               // static attacks (vanilla 0: normal throws have no friendly check)
        kShiftAim,             // grenadeShiftAim: 1 moves a hand grenade's aim point (up to kShiftMax) to
                               // the nearby point with the most enemies minus friendlies inside the blast,
                               // and holds the throw when no point scores at least +1 (vanilla 0)
        kShiftMax,             // grenadeShiftMax: metres the aim point may move (5)
        kShiftRadius,          // grenadeExplosionRadius: blast radius the scoring uses for friendlies
                               // (0 = the weapon's AI explosion radius)
        kShiftLethalMargin,    // grenadeLethalMargin: an enemy counts as hit within the blast radius
                               // minus this many metres (2: 9 m M67 -> 7 m)
        kShiftLead,            // grenadeShiftLead: seconds soldiers' velocities are projected for the
                               // scoring (2.8, the fuse); friendlies count at both positions
        kTraceAllThrows,       // grenadeTraceAllThrows: 1 applies the vanilla throw-path trace of "Ok to
                               // throw grenade" to every hand-grenade throw (vanilla 0: static attacks only)
        kFriendlyMargin,       // grenadeFriendlyMargin: metres added to the blast radius for friendlies in the
                               // grenadeShiftAim score (0: same radius as the blast)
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

#endif // AI_AIINTERFACE_OPENBF2AIGRENADESETTINGS_H
