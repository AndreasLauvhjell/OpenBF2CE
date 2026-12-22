// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.bot.plane* flight console switches for bot
// jets (AIDLL BBPFire3d.cpp and PlaneControl.cpp). No retail image defines them. Dedicated server image only.
//
// Every switch exists globally and per team as <name>.t1 / <name>.t2 (a negative team value = use the
// global value). Every default is vanilla. The values live in one OpenBF2AiBotPlaneSettings block that
// is published in the class manager the first time any of these switches is set, so a server that
// never sets them runs pure vanilla.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiBotPlaneSettings.h"
#include "../../Core/ClassManager.h"
#include "OpenBF2AiPlaneSortieLog.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

typedef OpenBF2AiBotPlaneSettings Settings;

Settings makeDefaults()
{
    // Global defaults; the team overrides start at -1 (use global).
    const float global[Settings::kKindCount] = {
        0.0f,   // kReturnCentre: vanilla return point
        0.0f,   // kLookAheadTime: vanilla 100 m probe
        0.0f,   // kLevelOnPullUp: vanilla bank
        0.0f,   // kBreakOffTime: no break-off
        0.0f,   // kBreakOffDist: no break-off
        2.0f,   // kBreakOffHold: 2 s (inert while kBreakOffTime and kBreakOffDist are 0)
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
    classManager->registerSimpleSingleton(std::string(kOpenBF2AiBotPlaneSettingsName), &settings());
    published = true;
}

float planeGet(int kind, int scope)
{
    return settings().values[kind][scope];
}

/// Console setter for one switch scope (0 = global, 1 / 2 = .t1 / .t2).
struct PlaneSetter
{
    PlaneSetter(int kind, int scope) : m_kind(kind), m_scope(scope) {}
    void operator()(float value) const
    {
        settings().values[m_kind][m_scope] = value;
        publish();
    }
    int m_kind;
    int m_scope;
};

/// Console setter of openbf2.sv.ailog.plane (any non-zero value = on).
struct PlaneLogSetter
{
    void operator()(float value) const { openbf2PlaneSortieLogSetEnabled(value != 0.0f); }
};

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// planeReturnCentre 0 = vanilla: a jet outside the combat area flies back to (worldSizeX / 2, 200,
// worldSizeZ / 2), which is the +X/+Z corner of the terrain because the world is centred on 0.
// 1 = fly back to the real terrain centre, at the ground height there plus the return clearance.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeReturnCentre", float, true, planeGet(Settings::kReturnCentre, 0),
                              PlaneSetter(Settings::kReturnCentre, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeReturnCentre.t1", float, true, planeGet(Settings::kReturnCentre, 1),
                              PlaneSetter(Settings::kReturnCentre, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeReturnCentre.t2", float, true, planeGet(Settings::kReturnCentre, 2),
                              PlaneSetter(Settings::kReturnCentre, 2), "openbf2.console")

// planeLookAheadTime 0 = vanilla: PlaneControl::towardsPoint (cruise, approach, idle, return) checks the
// terrain along a fixed 100 m line in the velocity direction. > 0 = a line of velocity * T seconds
// (length speed * T); the steep-dive test and the horizontal probe scale with it. Attack runs
// (aimAtDirection) keep vanilla.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeLookAheadTime", float, true, planeGet(Settings::kLookAheadTime, 0),
                              PlaneSetter(Settings::kLookAheadTime, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeLookAheadTime.t1", float, true, planeGet(Settings::kLookAheadTime, 1),
                              PlaneSetter(Settings::kLookAheadTime, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeLookAheadTime.t2", float, true, planeGet(Settings::kLookAheadTime, 2),
                              PlaneSetter(Settings::kLookAheadTime, 2), "openbf2.console")

// planeLevelOnPullUp 0 = vanilla. 1 = PlaneControl::towardsDirection scales the clamped wanted bank by
// (1 - altitudeFactor), so a jet below its clearance levels its wings and the elevator gets the climb.
// Both towardsPoint and aimAtDirection use it.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeLevelOnPullUp", float, true, planeGet(Settings::kLevelOnPullUp, 0),
                              PlaneSetter(Settings::kLevelOnPullUp, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeLevelOnPullUp.t1", float, true, planeGet(Settings::kLevelOnPullUp, 1),
                              PlaneSetter(Settings::kLevelOnPullUp, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeLevelOnPullUp.t2", float, true, planeGet(Settings::kLevelOnPullUp, 2),
                              PlaneSetter(Settings::kLevelOnPullUp, 2), "openbf2.console")

// planeBreakOffTime / planeBreakOffDist 0 = vanilla (both). While the firing target of an attack run
// (PlaneControl::aimAtDirection) is a jet or a helicopter and the two are closing, the bot breaks off
// once the distance is below max(planeBreakOffDist, closingSpeed * planeBreakOffTime): it steers away
// from the line of sight and up (or straight up-forward when already pulling up from low altitude) for
// at most planeBreakOffHold seconds, or until the distance has grown for 0.5 s, then attacks again.
// Ground targets keep vanilla.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffTime", float, true, planeGet(Settings::kBreakOffTime, 0),
                              PlaneSetter(Settings::kBreakOffTime, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffTime.t1", float, true, planeGet(Settings::kBreakOffTime, 1),
                              PlaneSetter(Settings::kBreakOffTime, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffTime.t2", float, true, planeGet(Settings::kBreakOffTime, 2),
                              PlaneSetter(Settings::kBreakOffTime, 2), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffDist", float, true, planeGet(Settings::kBreakOffDist, 0),
                              PlaneSetter(Settings::kBreakOffDist, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffDist.t1", float, true, planeGet(Settings::kBreakOffDist, 1),
                              PlaneSetter(Settings::kBreakOffDist, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffDist.t2", float, true, planeGet(Settings::kBreakOffDist, 2),
                              PlaneSetter(Settings::kBreakOffDist, 2), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffHold", float, true, planeGet(Settings::kBreakOffHold, 0),
                              PlaneSetter(Settings::kBreakOffHold, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffHold.t1", float, true, planeGet(Settings::kBreakOffHold, 1),
                              PlaneSetter(Settings::kBreakOffHold, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeBreakOffHold.t2", float, true, planeGet(Settings::kBreakOffHold, 2),
                              PlaneSetter(Settings::kBreakOffHold, 2), "openbf2.console")

// ailog.plane 1 = the [AI plane] sortie log lines (OpenBF2AiPlaneSortieLog.cpp and the AIDLL's
// returnCentre / pass lines); 0 (default) = none of them. Counting goes on either way. Logging only.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ailog.plane", float, true, openbf2PlaneSortieLogEnabled() ? 1.0f : 0.0f,
                              PlaneLogSetter(), "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
