// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.bot.heli* flight console switches for bot
// helicopters (AIDLL HeliControl::moveToPoint). No retail image defines them. Dedicated server image only.
//
// Every switch exists globally and per team as <name>.t1 / <name>.t2 (a negative team value = use the
// global value). Every default is the retail value of the moveToPoint static or literal it replaces. The
// values live in one OpenBF2AiBotHeliSettings block that is published in the class manager the first time
// any of these switches is set, so a server that never sets them runs the retail statics.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiBotHeliSettings.h"
#include "../../Core/ClassManager.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

typedef OpenBF2AiBotHeliSettings Settings;

Settings makeDefaults()
{
    // Global defaults (retail values); the team overrides start at -1 (use global).
    const float global[Settings::kKindCount] = {
        0.9f,    // kClimbSpeedCut: moveToPoint altitudeFactorTweak
        45.0f,   // kTurnSlowAngle: moveToPoint turn-error limit (degrees)
        5.0f,    // kTurnSlowSpeed: moveToPoint limitSpeedTo target while turning (m/s)
        35.0f,   // kMaxSpeed: moveToPoint maxSpeed (m/s)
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
    classManager->registerSimpleSingleton(std::string(kOpenBF2AiBotHeliSettingsName), &settings());
    published = true;
}

float heliGet(int kind, int scope)
{
    return settings().values[kind][scope];
}

/// Console setter for one switch scope (0 = global, 1 / 2 = .t1 / .t2).
struct HeliSetter
{
    HeliSetter(int kind, int scope) : m_kind(kind), m_scope(scope) {}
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

// heliClimbSpeedCut 0.9 = vanilla. moveToPoint's cruise speed is
// min(distance / 50, 1) * (1 - altitudeFactor * heliClimbSpeedCut) * heliMaxSpeed, where altitudeFactor
// (0..1) grows from 5 to 15 m below the wanted height: lower values keep more speed while climbing.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliClimbSpeedCut", float, true, heliGet(Settings::kClimbSpeedCut, 0),
                              HeliSetter(Settings::kClimbSpeedCut, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliClimbSpeedCut.t1", float, true, heliGet(Settings::kClimbSpeedCut, 1),
                              HeliSetter(Settings::kClimbSpeedCut, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliClimbSpeedCut.t2", float, true, heliGet(Settings::kClimbSpeedCut, 2),
                              HeliSetter(Settings::kClimbSpeedCut, 2), "openbf2.console")

// heliTurnSlowAngle 45 / heliTurnSlowSpeed 5 = vanilla. When moveToPoint's heading error is above
// heliTurnSlowAngle degrees the helicopter only turns and brakes to heliTurnSlowSpeed m/s forward.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliTurnSlowAngle", float, true, heliGet(Settings::kTurnSlowAngle, 0),
                              HeliSetter(Settings::kTurnSlowAngle, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliTurnSlowAngle.t1", float, true, heliGet(Settings::kTurnSlowAngle, 1),
                              HeliSetter(Settings::kTurnSlowAngle, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliTurnSlowAngle.t2", float, true, heliGet(Settings::kTurnSlowAngle, 2),
                              HeliSetter(Settings::kTurnSlowAngle, 2), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliTurnSlowSpeed", float, true, heliGet(Settings::kTurnSlowSpeed, 0),
                              HeliSetter(Settings::kTurnSlowSpeed, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliTurnSlowSpeed.t1", float, true, heliGet(Settings::kTurnSlowSpeed, 1),
                              HeliSetter(Settings::kTurnSlowSpeed, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliTurnSlowSpeed.t2", float, true, heliGet(Settings::kTurnSlowSpeed, 2),
                              HeliSetter(Settings::kTurnSlowSpeed, 2), "openbf2.console")

// heliMaxSpeed 35 = vanilla: moveToPoint's top cruise speed (m/s) beyond 50 m from the goal.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliMaxSpeed", float, true, heliGet(Settings::kMaxSpeed, 0),
                              HeliSetter(Settings::kMaxSpeed, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliMaxSpeed.t1", float, true, heliGet(Settings::kMaxSpeed, 1),
                              HeliSetter(Settings::kMaxSpeed, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.heliMaxSpeed.t2", float, true, heliGet(Settings::kMaxSpeed, 2),
                              HeliSetter(Settings::kMaxSpeed, 2), "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
