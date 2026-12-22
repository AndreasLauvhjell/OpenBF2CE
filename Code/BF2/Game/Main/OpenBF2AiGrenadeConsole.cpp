// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.bot.grenade* console switches for bot grenade
// team kills (AIDLL BAPConOkToThrowGrenade.cpp, BBFire.cpp, BBPFireInfantery.cpp). No retail image
// defines them. Dedicated server image only.
//
// Every switch exists globally and per team as <name>.t1 / <name>.t2 (a negative team value = use the
// global value). The defaults are the vanilla values, so a server that sets nothing, or sets the
// defaults, throws exactly like vanilla. The values live in one OpenBF2AiGrenadeSettings block that is
// published in the class manager the first time any of these switches is set.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiGrenadeSettings.h"
#include "../../Core/ClassManager.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

typedef OpenBF2AiGrenadeSettings Settings;

Settings makeDefaults()
{
    // Global defaults (vanilla); the team overrides start at -1 (use global).
    const float global[Settings::kKindCount] = {
        7.0f,   // kFriendlyRadius
        2.5f,   // kFriendlyHeight
        0.0f,   // kFriendlyLead
        0.0f,   // kMinRange
        0.0f,   // kLog: off
        0.0f,   // kWarnFriendlies: vanilla (no warning at the throw)
        12.0f,  // kWarnRadius
        0.0f,   // kCheckAllThrows: vanilla (friendly check on static attacks only)
        0.0f,   // kShiftAim: vanilla (no aim shift)
        5.0f,   // kShiftMax
        0.0f,   // kShiftRadius: the weapon's AI explosion radius
        2.0f,   // kShiftLethalMargin
        2.8f,   // kShiftLead
        0.0f,   // kTraceAllThrows: vanilla (trace on static attacks only)
        0.0f,   // kFriendlyMargin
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
    classManager->registerSimpleSingleton(std::string(kOpenBF2AiGrenadeSettingsName), &settings());
    published = true;
}

float grenadeGet(int kind, int scope)
{
    return settings().values[kind][scope];
}

/// Console setter for one switch scope (0 = global, 1 / 2 = .t1 / .t2).
struct GrenadeSetter
{
    GrenadeSetter(int kind, int scope) : m_kind(kind), m_scope(scope) {}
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

// Metres around the aim point that must be free of friendly soldiers before a bot throws (vanilla 7).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyRadius", float, true, grenadeGet(Settings::kFriendlyRadius, 0),
                              GrenadeSetter(Settings::kFriendlyRadius, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyRadius.t1", float, true, grenadeGet(Settings::kFriendlyRadius, 1),
                              GrenadeSetter(Settings::kFriendlyRadius, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyRadius.t2", float, true, grenadeGet(Settings::kFriendlyRadius, 2),
                              GrenadeSetter(Settings::kFriendlyRadius, 2), "openbf2.console")
// A friendly soldier counts only when its height differs from the aim point by less than this many metres (vanilla 2.5).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyHeight", float, true, grenadeGet(Settings::kFriendlyHeight, 0),
                              GrenadeSetter(Settings::kFriendlyHeight, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyHeight.t1", float, true, grenadeGet(Settings::kFriendlyHeight, 1),
                              GrenadeSetter(Settings::kFriendlyHeight, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyHeight.t2", float, true, grenadeGet(Settings::kFriendlyHeight, 2),
                              GrenadeSetter(Settings::kFriendlyHeight, 2), "openbf2.console")
// Seconds a friendly's current velocity is projected ahead; that position is checked too (vanilla 0).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyLead", float, true, grenadeGet(Settings::kFriendlyLead, 0),
                              GrenadeSetter(Settings::kFriendlyLead, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyLead.t1", float, true, grenadeGet(Settings::kFriendlyLead, 1),
                              GrenadeSetter(Settings::kFriendlyLead, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyLead.t2", float, true, grenadeGet(Settings::kFriendlyLead, 2),
                              GrenadeSetter(Settings::kFriendlyLead, 2), "openbf2.console")
// Thrown weapons are not chosen for, or thrown at, an aim point closer than this many metres (vanilla 0).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeMinRange", float, true, grenadeGet(Settings::kMinRange, 0),
                              GrenadeSetter(Settings::kMinRange, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeMinRange.t1", float, true, grenadeGet(Settings::kMinRange, 1),
                              GrenadeSetter(Settings::kMinRange, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeMinRange.t2", float, true, grenadeGet(Settings::kMinRange, 2),
                              GrenadeSetter(Settings::kMinRange, 2), "openbf2.console")

// 1 writes the [AI grenade] log lines (blocks, and one throw-to-detonation line per bot grenade) for this
// side's bots; 0 (default) writes none. Logging only.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeLog", float, true, grenadeGet(Settings::kLog, 0),
                              GrenadeSetter(Settings::kLog, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeLog.t1", float, true, grenadeGet(Settings::kLog, 1),
                              GrenadeSetter(Settings::kLog, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeLog.t2", float, true, grenadeGet(Settings::kLog, 2),
                              GrenadeSetter(Settings::kLog, 2), "openbf2.console")

// 1: when a bot throws a hand grenade, friendly bots within grenadeWarnRadius of its aim point get the
// vanilla grenade warning at once and flee from that point until the 2.8 s fuse has passed. 0 (default)
// is vanilla.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeWarnFriendlies", float, true, grenadeGet(Settings::kWarnFriendlies, 0),
                              GrenadeSetter(Settings::kWarnFriendlies, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeWarnFriendlies.t1", float, true, grenadeGet(Settings::kWarnFriendlies, 1),
                              GrenadeSetter(Settings::kWarnFriendlies, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeWarnFriendlies.t2", float, true, grenadeGet(Settings::kWarnFriendlies, 2),
                              GrenadeSetter(Settings::kWarnFriendlies, 2), "openbf2.console")
// Metres around the aim point within which grenadeWarnFriendlies warns friendly bots.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeWarnRadius", float, true, grenadeGet(Settings::kWarnRadius, 0),
                              GrenadeSetter(Settings::kWarnRadius, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeWarnRadius.t1", float, true, grenadeGet(Settings::kWarnRadius, 1),
                              GrenadeSetter(Settings::kWarnRadius, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeWarnRadius.t2", float, true, grenadeGet(Settings::kWarnRadius, 2),
                              GrenadeSetter(Settings::kWarnRadius, 2), "openbf2.console")


// 1: every hand-grenade throw must pass the friendly check (grenadeFriendlyRadius / Height / Lead and
// grenadeMinRange around the aim point), not only static attacks, and its aim point is recorded for
// grenadeWarnFriendlies and grenadeLog. 0 (default) is vanilla: only static attacks are checked.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeCheckAllThrows", float, true, grenadeGet(Settings::kCheckAllThrows, 0),
                              GrenadeSetter(Settings::kCheckAllThrows, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeCheckAllThrows.t1", float, true, grenadeGet(Settings::kCheckAllThrows, 1),
                              GrenadeSetter(Settings::kCheckAllThrows, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeCheckAllThrows.t2", float, true, grenadeGet(Settings::kCheckAllThrows, 2),
                              GrenadeSetter(Settings::kCheckAllThrows, 2), "openbf2.console")

// 1: a bot moves its hand grenade's aim point, up to grenadeShiftMax metres, to the candidate point that
// scores best: enemies within (blast radius - grenadeLethalMargin) minus friendlies (thrower included)
// within the blast radius, positions projected grenadeShiftLead seconds (friendlies also counted where
// they stand now). It does not throw while the best score is below +1. 0 (default) is vanilla.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftAim", float, true, grenadeGet(Settings::kShiftAim, 0),
                              GrenadeSetter(Settings::kShiftAim, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftAim.t1", float, true, grenadeGet(Settings::kShiftAim, 1),
                              GrenadeSetter(Settings::kShiftAim, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftAim.t2", float, true, grenadeGet(Settings::kShiftAim, 2),
                              GrenadeSetter(Settings::kShiftAim, 2), "openbf2.console")
// Metres the aim point may move for grenadeShiftAim.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftMax", float, true, grenadeGet(Settings::kShiftMax, 0),
                              GrenadeSetter(Settings::kShiftMax, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftMax.t1", float, true, grenadeGet(Settings::kShiftMax, 1),
                              GrenadeSetter(Settings::kShiftMax, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftMax.t2", float, true, grenadeGet(Settings::kShiftMax, 2),
                              GrenadeSetter(Settings::kShiftMax, 2), "openbf2.console")
// Blast radius the grenadeShiftAim scoring uses (0 = the weapon's AI explosion radius).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeExplosionRadius", float, true, grenadeGet(Settings::kShiftRadius, 0),
                              GrenadeSetter(Settings::kShiftRadius, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeExplosionRadius.t1", float, true, grenadeGet(Settings::kShiftRadius, 1),
                              GrenadeSetter(Settings::kShiftRadius, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeExplosionRadius.t2", float, true, grenadeGet(Settings::kShiftRadius, 2),
                              GrenadeSetter(Settings::kShiftRadius, 2), "openbf2.console")
// An enemy counts as hit within the blast radius minus this many metres (grenadeShiftAim).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeLethalMargin", float, true, grenadeGet(Settings::kShiftLethalMargin, 0),
                              GrenadeSetter(Settings::kShiftLethalMargin, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeLethalMargin.t1", float, true, grenadeGet(Settings::kShiftLethalMargin, 1),
                              GrenadeSetter(Settings::kShiftLethalMargin, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeLethalMargin.t2", float, true, grenadeGet(Settings::kShiftLethalMargin, 2),
                              GrenadeSetter(Settings::kShiftLethalMargin, 2), "openbf2.console")
// Seconds soldiers' velocities are projected for the grenadeShiftAim scoring (2.8 = the M67 fuse).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftLead", float, true, grenadeGet(Settings::kShiftLead, 0),
                              GrenadeSetter(Settings::kShiftLead, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftLead.t1", float, true, grenadeGet(Settings::kShiftLead, 1),
                              GrenadeSetter(Settings::kShiftLead, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeShiftLead.t2", float, true, grenadeGet(Settings::kShiftLead, 2),
                              GrenadeSetter(Settings::kShiftLead, 2), "openbf2.console")

// 1: every hand-grenade throw must pass the vanilla throw-path trace (3 m along the throw direction, then a
// straight line to the aim point; a hit 3.5 m or more short of the aim point holds the throw). 0 (default)
// is vanilla: only static attacks are traced.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeTraceAllThrows", float, true, grenadeGet(Settings::kTraceAllThrows, 0),
                              GrenadeSetter(Settings::kTraceAllThrows, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeTraceAllThrows.t1", float, true, grenadeGet(Settings::kTraceAllThrows, 1),
                              GrenadeSetter(Settings::kTraceAllThrows, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeTraceAllThrows.t2", float, true, grenadeGet(Settings::kTraceAllThrows, 2),
                              GrenadeSetter(Settings::kTraceAllThrows, 2), "openbf2.console")
// Metres added to the blast radius for friendlies in the grenadeShiftAim score (0 = same radius).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyMargin", float, true, grenadeGet(Settings::kFriendlyMargin, 0),
                              GrenadeSetter(Settings::kFriendlyMargin, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyMargin.t1", float, true, grenadeGet(Settings::kFriendlyMargin, 1),
                              GrenadeSetter(Settings::kFriendlyMargin, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.grenadeFriendlyMargin.t2", float, true, grenadeGet(Settings::kFriendlyMargin, 2),
                              GrenadeSetter(Settings::kFriendlyMargin, 2), "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
