// [CHOSEN, not recovered] Personal mod: the bot run-over team-kill switches shared by the dedicated
// server image (console side, Game/Main/OpenBF2AiRunOverConsole.cpp) and the AIDLL
// (CommonControls.cpp, CommunicationAgent.cpp, BBAvoid.cpp).
//
// The server publishes one OpenBF2AiRunOverSettings in the class manager under
// kOpenBF2AiRunOverSettingsName the first time any openbf2.sv.ai.bot.* run-over switch is set. Until
// then the AIDLL finds no singleton and every bot drives and dodges like vanilla. The block is a plain
// struct with no virtual functions, written by the console and read by the AIDLL in the same process.

#ifndef AI_AIINTERFACE_OPENBF2AIRUNOVERSETTINGS_H
#define AI_AIINTERFACE_OPENBF2AIRUNOVERSETTINGS_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the run-over settings block.
static const char* const kOpenBF2AiRunOverSettingsName = "OpenBF2AiRunOverSettings";

/// Run-over switch values per scope: index 0 is the global value, 1 and 2 the .t1 / .t2 overrides.
/// A negative team value means "use the global value". The side is always the bot's own side.
struct OpenBF2AiRunOverSettings
{
    enum Kind
    {
        kVehicleSoldierBrake = 0,   // vehicleSoldierBrake: 1 = a driving bot limits its speed for friendly
                                    // soldiers in its path (vanilla 0: soldiers are only honked at)
        kVehicleSoldierStopDist,    // vehicleSoldierStopDist: gap in metres (after both radii) where the
                                    // speed limit reaches 0
        kVehicleSoldierBrakeDecel,  // vehicleSoldierBrakeDecel: m/s^2 used for the limit
                                    // sqrt(2 * decel * (gap - stopDist))
        kVehicleSoldierBrakeRange,  // vehicleSoldierBrakeRange: gap in metres within which soldiers count;
                                    // 0 = the stopping distance v^2 / (2 * decel) + stopDist + 2 m
        kVehicleHornInterval,       // vehicleHornInterval: seconds between horns towards a bot (vanilla 20)
        kHornDodgeTime,             // hornDodgeTime: seconds a honked bot sidesteps the honking vehicle
                                    // (vanilla 0: the horn only doubles an avoid that already runs)
        kAvoidMinVehicleSpeed,      // avoidMinVehicleSpeed: a soldier ignores vehicles slower than this
                                    // many m/s (vanilla 2)
        kAvoidMinRelSpeed,          // avoidMinRelSpeed: a soldier ignores relative speeds below this many
                                    // m/s (vanilla 3)
        kAvoidLookAhead,            // avoidLookAhead: seconds a soldier predicts collisions ahead
                                    // (vanilla 0 = the soldier template's avoidCollisionLookAhead)
        kAvoidDrivenTargets,        // avoidDrivenTargets: 1 = the vehicle a soldier wants to enter or
                                    // repair counts as a threat while it is occupied (vanilla 0: never)
        kVehicleSoldierBrakeBoxWidth, // vehicleSoldierBrakeBoxWidth: 1 = the brake corridor is the hull's
                                    // half width + the soldier's radius + 0.5 m (0: both smallest radii)
        kVehicleSoldierBrakeClosing, // vehicleSoldierBrakeClosing: 1 = the limit adds the soldier's own
                                    // speed along our heading when he moves away from us
        kVehicleSoldierBrakeSides,  // vehicleSoldierBrakeSides: 1 = below 3 m/s soldiers beside the hull
                                    // count too, and the reverse move status reverses the corridor
        kVehicleSoldierSteer,       // vehicleSoldierSteer: 1 = checkCollisions offers friendly soldiers
                                    // in the path as obstacles, so the vehicle steers around them
        kVehicleSoldierBrakeNoStuck, // vehicleSoldierBrakeNoStuck: 1 = time spent held by the soldier brake
                                    // is progress for the stuck check
        kAvoidInsideRadius,         // avoidInsideRadius: 1 = a soldier already inside a moving vehicle's
                                    // collision radius sidesteps it (vanilla: no prediction, no avoid)
        kRunOverLog,                // runOverLog: 0 = no [AI runover] lines, 1 = 60 s summary and contact
                                    // lines, 2 = also the per-event lines
        kAvoidHullBox,              // avoidHullBox: 1 = a soldier also predicts collisions against the
                                    // vehicle's hull box + 1 m (vanilla: a sphere shrunk to 0.6)
        kAvoidKeepClear,            // avoidKeepClear: metres; a soldier within this distance of a friendly
                                    // moving vehicle's hull box steps away from it (0 = off, vanilla)
        kVehicleSoldierSweep,       // vehicleSoldierSweep: seconds; a driving bot stops while a friendly
                                    // soldier is inside its hull box moved that far ahead along its
                                    // velocity and yaw rate (0 = off, vanilla)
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

#endif // AI_AIINTERFACE_OPENBF2AIRUNOVERSETTINGS_H
