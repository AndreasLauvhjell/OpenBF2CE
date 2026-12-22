// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.bot.* console switches against bots running
// over team mates (AIDLL CommonControls.cpp, CommunicationAgent.cpp, BBAvoid.cpp). No retail image
// defines them. Dedicated server image only.
//
// Every switch exists globally and per team as <name>.t1 / <name>.t2 (a negative team value = use the
// global value). The defaults keep vanilla behaviour, so a server that sets nothing, or sets the
// defaults, drives and dodges exactly like vanilla. The values live in one OpenBF2AiRunOverSettings
// block that is published in the class manager the first time any of these switches is set.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiRunOverSettings.h"
#include "../../Core/ClassManager.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

typedef OpenBF2AiRunOverSettings Settings;

Settings makeDefaults()
{
    // Global defaults (vanilla, or no effect while the matching on/off switch is 0); the team
    // overrides start at -1 (use global).
    const float global[Settings::kKindCount] = {
        0.0f,   // kVehicleSoldierBrake
        4.0f,   // kVehicleSoldierStopDist
        4.0f,   // kVehicleSoldierBrakeDecel
        30.0f,   // kVehicleSoldierBrakeRange (0 = dynamic)
        20.0f,   // kVehicleHornInterval
        0.0f,   // kHornDodgeTime
        2.0f,   // kAvoidMinVehicleSpeed
        3.0f,   // kAvoidMinRelSpeed
        0.0f,   // kAvoidLookAhead
        0.0f,   // kAvoidDrivenTargets
        0.0f,   // kVehicleSoldierBrakeBoxWidth
        0.0f,   // kVehicleSoldierBrakeClosing
        0.0f,   // kVehicleSoldierBrakeSides
        0.0f,   // kVehicleSoldierSteer
        0.0f,   // kVehicleSoldierBrakeNoStuck
        0.0f,   // kAvoidInsideRadius
        0.0f,   // kRunOverLog: [AI runover] lines off by default
        0.0f,   // kAvoidHullBox
        0.0f,   // kAvoidKeepClear
        0.0f,   // kVehicleSoldierSweep
    };
    Settings s;
    for (int kind = 0; kind < Settings::kKindCount; ++kind)
    {
        s.values[kind][0] = global[kind];
        s.values[kind][1] = -1.0f;
        s.values[kind][2] = -1.0f;
    }
    return s;
}

Settings& settings()
{
    static Settings s = makeDefaults();
    return s;
}

/// Publishes the block for the AIDLL once the class manager exists. Repeated calls are harmless.
void publish()
{
    static bool published = false;
    if (published || !classManager)
        return;
    classManager->registerSimpleSingleton(std::string(kOpenBF2AiRunOverSettingsName), &settings());
    published = true;
}

float runOverGet(int kind, int scope)
{
    return settings().values[kind][scope];
}

/// Console setter for one switch scope (0 = global, 1 / 2 = .t1 / .t2).
struct RunOverSetter
{
    RunOverSetter(int kind, int scope) : m_kind(kind), m_scope(scope) {}
    void operator()(float value) const
    {
        settings().values[m_kind][m_scope] = value;
        publish();
    }
    int m_kind;
    int m_scope;
};

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 1 = a driving bot limits its speed for friendly soldiers in its path (vanilla 0).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrake", float, true, runOverGet(Settings::kVehicleSoldierBrake, 0),
                              RunOverSetter(Settings::kVehicleSoldierBrake, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrake.t1", float, true, runOverGet(Settings::kVehicleSoldierBrake, 1),
                              RunOverSetter(Settings::kVehicleSoldierBrake, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrake.t2", float, true, runOverGet(Settings::kVehicleSoldierBrake, 2),
                              RunOverSetter(Settings::kVehicleSoldierBrake, 2), "openbf2.console")
// Gap in metres (after both radii) to a friendly soldier where the speed limit reaches 0 (used only with vehicleSoldierBrake 1).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierStopDist", float, true, runOverGet(Settings::kVehicleSoldierStopDist, 0),
                              RunOverSetter(Settings::kVehicleSoldierStopDist, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierStopDist.t1", float, true, runOverGet(Settings::kVehicleSoldierStopDist, 1),
                              RunOverSetter(Settings::kVehicleSoldierStopDist, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierStopDist.t2", float, true, runOverGet(Settings::kVehicleSoldierStopDist, 2),
                              RunOverSetter(Settings::kVehicleSoldierStopDist, 2), "openbf2.console")
// Braking in m/s^2 for the limit sqrt(2 * decel * (gap - stopDist)) (used only with vehicleSoldierBrake 1).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeDecel", float, true, runOverGet(Settings::kVehicleSoldierBrakeDecel, 0),
                              RunOverSetter(Settings::kVehicleSoldierBrakeDecel, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeDecel.t1", float, true, runOverGet(Settings::kVehicleSoldierBrakeDecel, 1),
                              RunOverSetter(Settings::kVehicleSoldierBrakeDecel, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeDecel.t2", float, true, runOverGet(Settings::kVehicleSoldierBrakeDecel, 2),
                              RunOverSetter(Settings::kVehicleSoldierBrakeDecel, 2), "openbf2.console")
// Gap in metres within which friendly soldiers ahead count, 0 = the stopping distance v^2 / (2 * decel)
// + stopDist + 2 m (used only with vehicleSoldierBrake 1).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeRange", float, true, runOverGet(Settings::kVehicleSoldierBrakeRange, 0),
                              RunOverSetter(Settings::kVehicleSoldierBrakeRange, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeRange.t1", float, true, runOverGet(Settings::kVehicleSoldierBrakeRange, 1),
                              RunOverSetter(Settings::kVehicleSoldierBrakeRange, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeRange.t2", float, true, runOverGet(Settings::kVehicleSoldierBrakeRange, 2),
                              RunOverSetter(Settings::kVehicleSoldierBrakeRange, 2), "openbf2.console")
// Seconds between horns from one driving bot towards bots (vanilla 20; towards humans stays 5).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleHornInterval", float, true, runOverGet(Settings::kVehicleHornInterval, 0),
                              RunOverSetter(Settings::kVehicleHornInterval, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleHornInterval.t1", float, true, runOverGet(Settings::kVehicleHornInterval, 1),
                              RunOverSetter(Settings::kVehicleHornInterval, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleHornInterval.t2", float, true, runOverGet(Settings::kVehicleHornInterval, 2),
                              RunOverSetter(Settings::kVehicleHornInterval, 2), "openbf2.console")
// Seconds a honked bot sidesteps the honking vehicle (vanilla 0 = the horn moves nobody).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.hornDodgeTime", float, true, runOverGet(Settings::kHornDodgeTime, 0),
                              RunOverSetter(Settings::kHornDodgeTime, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.hornDodgeTime.t1", float, true, runOverGet(Settings::kHornDodgeTime, 1),
                              RunOverSetter(Settings::kHornDodgeTime, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.hornDodgeTime.t2", float, true, runOverGet(Settings::kHornDodgeTime, 2),
                              RunOverSetter(Settings::kHornDodgeTime, 2), "openbf2.console")
// A soldier ignores vehicles slower than this many m/s (vanilla 2).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidMinVehicleSpeed", float, true, runOverGet(Settings::kAvoidMinVehicleSpeed, 0),
                              RunOverSetter(Settings::kAvoidMinVehicleSpeed, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidMinVehicleSpeed.t1", float, true, runOverGet(Settings::kAvoidMinVehicleSpeed, 1),
                              RunOverSetter(Settings::kAvoidMinVehicleSpeed, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidMinVehicleSpeed.t2", float, true, runOverGet(Settings::kAvoidMinVehicleSpeed, 2),
                              RunOverSetter(Settings::kAvoidMinVehicleSpeed, 2), "openbf2.console")
// A soldier ignores relative speeds below this many m/s (vanilla 3).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidMinRelSpeed", float, true, runOverGet(Settings::kAvoidMinRelSpeed, 0),
                              RunOverSetter(Settings::kAvoidMinRelSpeed, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidMinRelSpeed.t1", float, true, runOverGet(Settings::kAvoidMinRelSpeed, 1),
                              RunOverSetter(Settings::kAvoidMinRelSpeed, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidMinRelSpeed.t2", float, true, runOverGet(Settings::kAvoidMinRelSpeed, 2),
                              RunOverSetter(Settings::kAvoidMinRelSpeed, 2), "openbf2.console")
// Seconds a soldier predicts vehicle collisions ahead (vanilla 0 = the soldier template's value).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidLookAhead", float, true, runOverGet(Settings::kAvoidLookAhead, 0),
                              RunOverSetter(Settings::kAvoidLookAhead, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidLookAhead.t1", float, true, runOverGet(Settings::kAvoidLookAhead, 1),
                              RunOverSetter(Settings::kAvoidLookAhead, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidLookAhead.t2", float, true, runOverGet(Settings::kAvoidLookAhead, 2),
                              RunOverSetter(Settings::kAvoidLookAhead, 2), "openbf2.console")
// 1 = the vehicle a soldier wants to enter or repair is a threat while occupied (vanilla 0).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidDrivenTargets", float, true, runOverGet(Settings::kAvoidDrivenTargets, 0),
                              RunOverSetter(Settings::kAvoidDrivenTargets, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidDrivenTargets.t1", float, true, runOverGet(Settings::kAvoidDrivenTargets, 1),
                              RunOverSetter(Settings::kAvoidDrivenTargets, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidDrivenTargets.t2", float, true, runOverGet(Settings::kAvoidDrivenTargets, 2),
                              RunOverSetter(Settings::kAvoidDrivenTargets, 2), "openbf2.console")
// 1 = the brake corridor is the hull's half width + the soldier's radius + 0.5 m (0: both smallest radii).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeBoxWidth", float, true, runOverGet(Settings::kVehicleSoldierBrakeBoxWidth, 0),
                              RunOverSetter(Settings::kVehicleSoldierBrakeBoxWidth, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeBoxWidth.t1", float, true, runOverGet(Settings::kVehicleSoldierBrakeBoxWidth, 1),
                              RunOverSetter(Settings::kVehicleSoldierBrakeBoxWidth, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeBoxWidth.t2", float, true, runOverGet(Settings::kVehicleSoldierBrakeBoxWidth, 2),
                              RunOverSetter(Settings::kVehicleSoldierBrakeBoxWidth, 2), "openbf2.console")
// 1 = the brake limit adds the soldier's speed away from the vehicle (closing speed).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeClosing", float, true, runOverGet(Settings::kVehicleSoldierBrakeClosing, 0),
                              RunOverSetter(Settings::kVehicleSoldierBrakeClosing, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeClosing.t1", float, true, runOverGet(Settings::kVehicleSoldierBrakeClosing, 1),
                              RunOverSetter(Settings::kVehicleSoldierBrakeClosing, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeClosing.t2", float, true, runOverGet(Settings::kVehicleSoldierBrakeClosing, 2),
                              RunOverSetter(Settings::kVehicleSoldierBrakeClosing, 2), "openbf2.console")
// 1 = below 3 m/s soldiers beside the hull count too; the reverse move status reverses the corridor.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeSides", float, true, runOverGet(Settings::kVehicleSoldierBrakeSides, 0),
                              RunOverSetter(Settings::kVehicleSoldierBrakeSides, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeSides.t1", float, true, runOverGet(Settings::kVehicleSoldierBrakeSides, 1),
                              RunOverSetter(Settings::kVehicleSoldierBrakeSides, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeSides.t2", float, true, runOverGet(Settings::kVehicleSoldierBrakeSides, 2),
                              RunOverSetter(Settings::kVehicleSoldierBrakeSides, 2), "openbf2.console")
// 1 = a friendly soldier in the path is a steering obstacle (checkCollisions).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierSteer", float, true, runOverGet(Settings::kVehicleSoldierSteer, 0),
                              RunOverSetter(Settings::kVehicleSoldierSteer, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierSteer.t1", float, true, runOverGet(Settings::kVehicleSoldierSteer, 1),
                              RunOverSetter(Settings::kVehicleSoldierSteer, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierSteer.t2", float, true, runOverGet(Settings::kVehicleSoldierSteer, 2),
                              RunOverSetter(Settings::kVehicleSoldierSteer, 2), "openbf2.console")
// 1 = time held by the soldier brake counts as progress for the stuck check.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeNoStuck", float, true, runOverGet(Settings::kVehicleSoldierBrakeNoStuck, 0),
                              RunOverSetter(Settings::kVehicleSoldierBrakeNoStuck, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeNoStuck.t1", float, true, runOverGet(Settings::kVehicleSoldierBrakeNoStuck, 1),
                              RunOverSetter(Settings::kVehicleSoldierBrakeNoStuck, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierBrakeNoStuck.t2", float, true, runOverGet(Settings::kVehicleSoldierBrakeNoStuck, 2),
                              RunOverSetter(Settings::kVehicleSoldierBrakeNoStuck, 2), "openbf2.console")
// 1 = a soldier inside a moving vehicle's collision radius sidesteps it.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidInsideRadius", float, true, runOverGet(Settings::kAvoidInsideRadius, 0),
                              RunOverSetter(Settings::kAvoidInsideRadius, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidInsideRadius.t1", float, true, runOverGet(Settings::kAvoidInsideRadius, 1),
                              RunOverSetter(Settings::kAvoidInsideRadius, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidInsideRadius.t2", float, true, runOverGet(Settings::kAvoidInsideRadius, 2),
                              RunOverSetter(Settings::kAvoidInsideRadius, 2), "openbf2.console")
// [AI runover] lines: 0 = none, 1 = 60 s summary and contact lines (default), 2 = also event lines.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.runOverLog", float, true, runOverGet(Settings::kRunOverLog, 0),
                              RunOverSetter(Settings::kRunOverLog, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.runOverLog.t1", float, true, runOverGet(Settings::kRunOverLog, 1),
                              RunOverSetter(Settings::kRunOverLog, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.runOverLog.t2", float, true, runOverGet(Settings::kRunOverLog, 2),
                              RunOverSetter(Settings::kRunOverLog, 2), "openbf2.console")
// 1 = soldiers also predict collisions against the vehicle's hull box + 1 m (vanilla 0).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidHullBox", float, true, runOverGet(Settings::kAvoidHullBox, 0),
                              RunOverSetter(Settings::kAvoidHullBox, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidHullBox.t1", float, true, runOverGet(Settings::kAvoidHullBox, 1),
                              RunOverSetter(Settings::kAvoidHullBox, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidHullBox.t2", float, true, runOverGet(Settings::kAvoidHullBox, 2),
                              RunOverSetter(Settings::kAvoidHullBox, 2), "openbf2.console")
// Metres: a soldier this close to a friendly moving vehicle's hull box steps away from it (0 = off).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidKeepClear", float, true, runOverGet(Settings::kAvoidKeepClear, 0),
                              RunOverSetter(Settings::kAvoidKeepClear, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidKeepClear.t1", float, true, runOverGet(Settings::kAvoidKeepClear, 1),
                              RunOverSetter(Settings::kAvoidKeepClear, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.avoidKeepClear.t2", float, true, runOverGet(Settings::kAvoidKeepClear, 2),
                              RunOverSetter(Settings::kAvoidKeepClear, 2), "openbf2.console")
// Seconds: a driving bot stops while a friendly soldier is inside its hull box predicted that far ahead (0 = off).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierSweep", float, true, runOverGet(Settings::kVehicleSoldierSweep, 0),
                              RunOverSetter(Settings::kVehicleSoldierSweep, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierSweep.t1", float, true, runOverGet(Settings::kVehicleSoldierSweep, 1),
                              RunOverSetter(Settings::kVehicleSoldierSweep, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.vehicleSoldierSweep.t2", float, true, runOverGet(Settings::kVehicleSoldierSweep, 2),
                              RunOverSetter(Settings::kVehicleSoldierSweep, 2), "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
