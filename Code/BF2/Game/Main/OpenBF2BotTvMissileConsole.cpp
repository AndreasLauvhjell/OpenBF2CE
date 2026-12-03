// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.bot.tvMissile* console switches for bot gunners
// with TV-guided launchers (AI/AIInterface/OpenBF2AiTvMissileSettings.h). No retail image defines them.
// Dedicated server image only.
//
// Every switch exists globally and per team as <name>.t1 / <name>.t2 (a negative team value = use the
// global value), except minRange / maxRange, which shape the one AI weapon template both teams share.
// tvMissile 0 (the default) is vanilla. The values live in one OpenBF2AiTvMissileSettings block that is
// published in the class manager the first time any of these switches is set, so a server that never
// sets them runs pure vanilla (the engine hooks and the AIDLL find no block).

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiTvMissileSettings.h"
#include "../../Core/ClassManager.h"
#include "../Objects/Weapons/BotTvMissile.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

typedef OpenBF2AiTvMissileSettings Settings;

Settings makeDefaults()
{
    // Global defaults; the team overrides start at -1 (use global).
    const float global[Settings::kKindCount] = {
        0.0f,      // kMode: vanilla
        3.0f,      // kAimError: metres, random offset radius per launch
        0.5f,      // kAimDelay: seconds the steer point lags the target
        1.0f,      // kAimUp: metres above the target's root position
        1.0f,      // kLineOfFire: fire only with a clear line, else the gun
        1.0f,      // kLog: [tvbot] lines on (still needs openbf2.sv.debug.log where it exists)
        50.0f,     // kMinRange: code-made AI weapon template, metres
        1200.0f,   // kMaxRange: code-made AI weapon template, metres
    };
    Settings s;
    for (int kind = 0; kind < Settings::kKindCount; ++kind)
    {
        s.values[kind][0] = global[kind];
        s.values[kind][1] = -1.0f;
        s.values[kind][2] = -1.0f;
    }
    s.setAiTarget = &world::bottv::setAiTarget;
    s.logLine = &world::bottv::logLine;
    s.codeTemplates = 0;
    return s;
}

Settings& settings()
{
    static Settings s = makeDefaults();
    return s;
}

/// Publishes the block for the engine hooks and the AIDLL once the class manager exists.
void publish()
{
    static bool published = false;
    if (published || !classManager)
        return;
    classManager->registerSimpleSingleton(std::string(kOpenBF2AiTvMissileSettingsName), &settings());
    published = true;
}

float tvGet(int kind, int scope)
{
    return settings().values[kind][scope];
}

/// Console setter for one switch scope (0 = global, 1 / 2 = .t1 / .t2).
struct TvSetter
{
    TvSetter(int kind, int scope) : m_kind(kind), m_scope(scope) {}
    void operator()(float value) const
    {
        settings().values[m_kind][m_scope] = value;
        publish();
    }
    int m_kind;
    int m_scope;
};

/// Console setter for the global-only range switches; a negative value is ignored.
struct TvRangeSetter
{
    TvRangeSetter(int kind, int scope) : m_kind(kind) { (void)scope; }   // scope: always the global value
    void operator()(float value) const
    {
        if (value < 0.0f)
            return;
        settings().values[m_kind][0] = value;
        publish();
    }
    int m_kind;
};

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// tvMissile 0 = vanilla, 1 = bot gunners use TV-guided launchers: code-made AI weapon template for
// launchers without aiTemplate, AI weapon selection of isSelectable 0 seat weapons, no missile camera
// for bots, server steering to the AI target, fire gate (lineOfFire), [tvbot] log.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile", float, true, tvGet(Settings::kMode, 0),
                              TvSetter(Settings::kMode, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.t1", float, true, tvGet(Settings::kMode, 1),
                              TvSetter(Settings::kMode, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.t2", float, true, tvGet(Settings::kMode, 2),
                              TvSetter(Settings::kMode, 2), "openbf2.console")
// Radius in metres of the random aim offset around the steer point, drawn once per launch. 0 = none.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimError", float, true, tvGet(Settings::kAimError, 0),
                              TvSetter(Settings::kAimError, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimError.t1", float, true, tvGet(Settings::kAimError, 1),
                              TvSetter(Settings::kAimError, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimError.t2", float, true, tvGet(Settings::kAimError, 2),
                              TvSetter(Settings::kAimError, 2), "openbf2.console")
// Seconds the steer point lags the target's position (the operator's reaction time). 0 = none.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimDelay", float, true, tvGet(Settings::kAimDelay, 0),
                              TvSetter(Settings::kAimDelay, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimDelay.t1", float, true, tvGet(Settings::kAimDelay, 1),
                              TvSetter(Settings::kAimDelay, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimDelay.t2", float, true, tvGet(Settings::kAimDelay, 2),
                              TvSetter(Settings::kAimDelay, 2), "openbf2.console")
// Metres above the target's root position the steer point sits (vehicle origins sit low).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimUp", float, true, tvGet(Settings::kAimUp, 0),
                              TvSetter(Settings::kAimUp, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimUp.t1", float, true, tvGet(Settings::kAimUp, 1),
                              TvSetter(Settings::kAimUp, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.aimUp.t2", float, true, tvGet(Settings::kAimUp, 2),
                              TvSetter(Settings::kAimUp, 2), "openbf2.console")
// 1 = a bot fires the TV launcher only with a clear line (terrain + objects) from the launcher to the
// target, and picks another weapon (the gun) when it is blocked. 0 = the retail look check only.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.lineOfFire", float, true, tvGet(Settings::kLineOfFire, 0),
                              TvSetter(Settings::kLineOfFire, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.lineOfFire.t1", float, true, tvGet(Settings::kLineOfFire, 1),
                              TvSetter(Settings::kLineOfFire, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.lineOfFire.t2", float, true, tvGet(Settings::kLineOfFire, 2),
                              TvSetter(Settings::kLineOfFire, 2), "openbf2.console")
// 1 = [tvbot] log lines for the side (also gated by openbf2.sv.debug.log where that switch exists).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.log", float, true, tvGet(Settings::kLog, 0),
                              TvSetter(Settings::kLog, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.log.t1", float, true, tvGet(Settings::kLog, 1),
                              TvSetter(Settings::kLog, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.log.t2", float, true, tvGet(Settings::kLog, 2),
                              TvSetter(Settings::kLog, 2), "openbf2.console")
// Range in metres of the code-made AI weapon template (global only; data templates keep their own).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.minRange", float, true, tvGet(Settings::kMinRange, 0),
                              TvRangeSetter(Settings::kMinRange, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.tvMissile.maxRange", float, true, tvGet(Settings::kMaxRange, 0),
                              TvRangeSetter(Settings::kMaxRange, 0), "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
