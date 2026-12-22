// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.bot.planeTakeoff* console switches for the bot
// jet take-off (AIDLL PlaneControl.cpp). No retail image defines them. Dedicated server image only.
//
// Every switch exists globally and per team as <name>.t1 / <name>.t2 (a negative team value = use the
// global value). planeTakeoff 0 (the default) is vanilla; the other values only matter in mode 1.
// The values live in one OpenBF2AiTakeoffSettings block that is published in the class manager the
// first time any of these switches is set, so a server that never sets them runs pure vanilla.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiTakeoffSettings.h"
#include "../../Core/ClassManager.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

typedef OpenBF2AiTakeoffSettings Settings;

Settings makeDefaults()
{
    // Global defaults; the team overrides start at -1 (use global).
    const float global[Settings::kKindCount] = {
        0.0f,     // kMode: vanilla
        0.3f,     // kRotateSpeed: start the pull-up at 30 % of max speed
        0.1f,     // kRotateRamp: full climb angle at 40 % of max speed
        30.0f,    // kClimbAngle: degrees
        100.0f,   // kHeight: metres before the normal AI may turn (vanilla hands over at 50 m)
        3.0f,     // kSteerGain
        0.5f,     // kSteerDamping: seconds
        4.0f,     // kPitchGain
        60.0f,    // kTimeout: seconds (log only)
        5.0f,     // kBoostDelay: seconds (only used when kBoostTime > 0)
        10.0f,    // kBoostTime: seconds of afterburner during the take-off (0 = none)
        0.0f,     // kHeightRef: height above the aerial grid (vanilla reference)
        0.0f,     // kLog: [AI takeoff] lines off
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
    classManager->registerSimpleSingleton(std::string(kOpenBF2AiTakeoffSettingsName), &settings());
    published = true;
}

float takeoffGet(int kind, int scope)
{
    return settings().values[kind][scope];
}

/// Console setter for one switch scope (0 = global, 1 / 2 = .t1 / .t2).
struct TakeoffSetter
{
    TakeoffSetter(int kind, int scope) : m_kind(kind), m_scope(scope) {}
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

// planeTakeoff 0 = vanilla, 1 = take-off phase: hold the spawn heading with the rudder only, wings
// level, neutral stick until the rotate speed, then pull up to the climb angle and climb straight to
// planeTakeoffHeight before the normal AI flies the jet.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoff", float, true, takeoffGet(Settings::kMode, 0),
                              TakeoffSetter(Settings::kMode, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoff.t1", float, true, takeoffGet(Settings::kMode, 1),
                              TakeoffSetter(Settings::kMode, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoff.t2", float, true, takeoffGet(Settings::kMode, 2),
                              TakeoffSetter(Settings::kMode, 2), "openbf2.console")
// Fraction of the jet's max speed where the pull-up starts.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffRotateSpeed", float, true, takeoffGet(Settings::kRotateSpeed, 0),
                              TakeoffSetter(Settings::kRotateSpeed, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffRotateSpeed.t1", float, true, takeoffGet(Settings::kRotateSpeed, 1),
                              TakeoffSetter(Settings::kRotateSpeed, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffRotateSpeed.t2", float, true, takeoffGet(Settings::kRotateSpeed, 2),
                              TakeoffSetter(Settings::kRotateSpeed, 2), "openbf2.console")
// Extra fraction of max speed over which the wanted nose angle grows from 0 to the climb angle.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffRotateRamp", float, true, takeoffGet(Settings::kRotateRamp, 0),
                              TakeoffSetter(Settings::kRotateRamp, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffRotateRamp.t1", float, true, takeoffGet(Settings::kRotateRamp, 1),
                              TakeoffSetter(Settings::kRotateRamp, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffRotateRamp.t2", float, true, takeoffGet(Settings::kRotateRamp, 2),
                              TakeoffSetter(Settings::kRotateRamp, 2), "openbf2.console")
// Nose angle above the horizon (degrees) held during the climb.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffClimbAngle", float, true, takeoffGet(Settings::kClimbAngle, 0),
                              TakeoffSetter(Settings::kClimbAngle, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffClimbAngle.t1", float, true, takeoffGet(Settings::kClimbAngle, 1),
                              TakeoffSetter(Settings::kClimbAngle, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffClimbAngle.t2", float, true, takeoffGet(Settings::kClimbAngle, 2),
                              TakeoffSetter(Settings::kClimbAngle, 2), "openbf2.console")
// Altitude (metres) the jet must pass, together with vanilla's half max speed, before it is airborne.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffHeight", float, true, takeoffGet(Settings::kHeight, 0),
                              TakeoffSetter(Settings::kHeight, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffHeight.t1", float, true, takeoffGet(Settings::kHeight, 1),
                              TakeoffSetter(Settings::kHeight, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffHeight.t2", float, true, takeoffGet(Settings::kHeight, 2),
                              TakeoffSetter(Settings::kHeight, 2), "openbf2.console")
// Rudder per unit of heading error.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffSteerGain", float, true, takeoffGet(Settings::kSteerGain, 0),
                              TakeoffSetter(Settings::kSteerGain, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffSteerGain.t1", float, true, takeoffGet(Settings::kSteerGain, 1),
                              TakeoffSetter(Settings::kSteerGain, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffSteerGain.t2", float, true, takeoffGet(Settings::kSteerGain, 2),
                              TakeoffSetter(Settings::kSteerGain, 2), "openbf2.console")
// Seconds of yaw rate the rudder looks ahead (stops the swing past the heading).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffSteerDamping", float, true, takeoffGet(Settings::kSteerDamping, 0),
                              TakeoffSetter(Settings::kSteerDamping, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffSteerDamping.t1", float, true, takeoffGet(Settings::kSteerDamping, 1),
                              TakeoffSetter(Settings::kSteerDamping, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffSteerDamping.t2", float, true, takeoffGet(Settings::kSteerDamping, 2),
                              TakeoffSetter(Settings::kSteerDamping, 2), "openbf2.console")
// Stick per unit of nose-angle error during the rotation and climb.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffPitchGain", float, true, takeoffGet(Settings::kPitchGain, 0),
                              TakeoffSetter(Settings::kPitchGain, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffPitchGain.t1", float, true, takeoffGet(Settings::kPitchGain, 1),
                              TakeoffSetter(Settings::kPitchGain, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffPitchGain.t2", float, true, takeoffGet(Settings::kPitchGain, 2),
                              TakeoffSetter(Settings::kPitchGain, 2), "openbf2.console")
// Seconds after the first take-off tick before an unfinished take-off is logged as outcome=timeout.
// Logging only; 0 or less = never.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffTimeout", float, true, takeoffGet(Settings::kTimeout, 0),
                              TakeoffSetter(Settings::kTimeout, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffTimeout.t1", float, true, takeoffGet(Settings::kTimeout, 1),
                              TakeoffSetter(Settings::kTimeout, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffTimeout.t2", float, true, takeoffGet(Settings::kTimeout, 2),
                              TakeoffSetter(Settings::kTimeout, 2), "openbf2.console")
// Seconds after the first take-off tick before the afterburner (sprint input) is held.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffBoostDelay", float, true, takeoffGet(Settings::kBoostDelay, 0),
                              TakeoffSetter(Settings::kBoostDelay, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffBoostDelay.t1", float, true, takeoffGet(Settings::kBoostDelay, 1),
                              TakeoffSetter(Settings::kBoostDelay, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffBoostDelay.t2", float, true, takeoffGet(Settings::kBoostDelay, 2),
                              TakeoffSetter(Settings::kBoostDelay, 2), "openbf2.console")
// Seconds the afterburner is held during the take-off (stops at the hand-over at the latest); 0 = none.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffBoostTime", float, true, takeoffGet(Settings::kBoostTime, 0),
                              TakeoffSetter(Settings::kBoostTime, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffBoostTime.t1", float, true, takeoffGet(Settings::kBoostTime, 1),
                              TakeoffSetter(Settings::kBoostTime, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffBoostTime.t2", float, true, takeoffGet(Settings::kBoostTime, 2),
                              TakeoffSetter(Settings::kBoostTime, 2), "openbf2.console")
// 0 = planeTakeoffHeight is measured above the AI aerial grid under the jet (vanilla reference),
// 1 = above the jet's height on its first take-off tick.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffHeightRef", float, true, takeoffGet(Settings::kHeightRef, 0),
                              TakeoffSetter(Settings::kHeightRef, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffHeightRef.t1", float, true, takeoffGet(Settings::kHeightRef, 1),
                              TakeoffSetter(Settings::kHeightRef, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffHeightRef.t2", float, true, takeoffGet(Settings::kHeightRef, 2),
                              TakeoffSetter(Settings::kHeightRef, 2), "openbf2.console")
// 1 = write the [AI takeoff] log lines to stderr for the side (logging only, no behaviour change).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffLog", float, true, takeoffGet(Settings::kLog, 0),
                              TakeoffSetter(Settings::kLog, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffLog.t1", float, true, takeoffGet(Settings::kLog, 1),
                              TakeoffSetter(Settings::kLog, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTakeoffLog.t2", float, true, takeoffGet(Settings::kLog, 2),
                              TakeoffSetter(Settings::kLog, 2), "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
