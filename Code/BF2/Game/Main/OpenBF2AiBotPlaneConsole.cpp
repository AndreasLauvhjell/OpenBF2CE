// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.bot.plane* flight console switches for bot
// jets (AIDLL BBPFire3d.cpp, PlaneControl.cpp, BBFire3d.cpp and BAPCConBombPrecision3d.cpp). No retail image defines them. Dedicated server image only.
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
        0.0f,   // kTargetCrowd: off
        15.0f,  // kTargetCrowdRadius: 15 m (inert while kTargetCrowd and kTargetFriendlyVeto are 0)
        0.0f,   // kTargetCrowdLos: off
        0.0f,   // kTargetFriendlyVeto: off
        0.0f,   // kTargetShare: off
        0.0f,   // kTargetFlag: off
        100.0f, // kTargetFlagRadius: 100 m (inert while kTargetFlag is 0)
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

// Jet ground-target selection (AIDLL BBFire3d::updateUrgencyWithTarget and BAPCConBombPrecision3d).
// Only for a bot whose equipment is a jet (air, not a helicopter) scoring a target that is not an air
// target; every other bot and target keeps the vanilla score. All factors multiply the vanilla score.
//
// planeTargetCrowd w (0 = off): score x (1 + w x max(net - 1, 0)), net = enemies - friends within
// planeTargetCrowdRadius metres (3D) of the target. Enemies come only from the bot's own sensed objects
// (the candidate loop's flags test); the target itself counts once. Friends are own-team soldiers on foot
// and occupied own-team vehicles from the information grid (team knowledge).
// planeTargetCrowdLos 1: an enemy (other than the target) counts only with a clear line from the target
// position + 1 m to it + 1 m (the senses' collideLineWithWorld; at most 8 rays per candidate, cached 1 s).
// planeTargetFriendlyVeto 1: a target with friends > 0 and net <= 0 scores 0, and a jet bomb drop is held
// while friends within the radius of the predicted impact point are > 0 and >= enemies there.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowd", float, true, planeGet(Settings::kTargetCrowd, 0),
                              PlaneSetter(Settings::kTargetCrowd, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowd.t1", float, true, planeGet(Settings::kTargetCrowd, 1),
                              PlaneSetter(Settings::kTargetCrowd, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowd.t2", float, true, planeGet(Settings::kTargetCrowd, 2),
                              PlaneSetter(Settings::kTargetCrowd, 2), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowdRadius", float, true,
                              planeGet(Settings::kTargetCrowdRadius, 0), PlaneSetter(Settings::kTargetCrowdRadius, 0),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowdRadius.t1", float, true,
                              planeGet(Settings::kTargetCrowdRadius, 1), PlaneSetter(Settings::kTargetCrowdRadius, 1),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowdRadius.t2", float, true,
                              planeGet(Settings::kTargetCrowdRadius, 2), PlaneSetter(Settings::kTargetCrowdRadius, 2),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowdLos", float, true, planeGet(Settings::kTargetCrowdLos, 0),
                              PlaneSetter(Settings::kTargetCrowdLos, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowdLos.t1", float, true, planeGet(Settings::kTargetCrowdLos, 1),
                              PlaneSetter(Settings::kTargetCrowdLos, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetCrowdLos.t2", float, true, planeGet(Settings::kTargetCrowdLos, 2),
                              PlaneSetter(Settings::kTargetCrowdLos, 2), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFriendlyVeto", float, true,
                              planeGet(Settings::kTargetFriendlyVeto, 0), PlaneSetter(Settings::kTargetFriendlyVeto, 0),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFriendlyVeto.t1", float, true,
                              planeGet(Settings::kTargetFriendlyVeto, 1), PlaneSetter(Settings::kTargetFriendlyVeto, 1),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFriendlyVeto.t2", float, true,
                              planeGet(Settings::kTargetFriendlyVeto, 2), PlaneSetter(Settings::kTargetFriendlyVeto, 2),
                              "openbf2.console")

// planeTargetShare k (0 = off): score x 1 / (1 + k x n), n = other AI jets of the same team whose firing
// target is this candidate.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetShare", float, true, planeGet(Settings::kTargetShare, 0),
                              PlaneSetter(Settings::kTargetShare, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetShare.t1", float, true, planeGet(Settings::kTargetShare, 1),
                              PlaneSetter(Settings::kTargetShare, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetShare.t2", float, true, planeGet(Settings::kTargetShare, 2),
                              PlaneSetter(Settings::kTargetShare, 2), "openbf2.console")

// planeTargetFlag f (0 = off): score x (1 + f) when the target is within planeTargetFlagRadius metres (XZ)
// of a frontline control point: a takeable control point that one of the teams is taking over from the
// other right now, or that the strategic AI of the bot's team has units assigned to (attack or defend).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFlag", float, true, planeGet(Settings::kTargetFlag, 0),
                              PlaneSetter(Settings::kTargetFlag, 0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFlag.t1", float, true, planeGet(Settings::kTargetFlag, 1),
                              PlaneSetter(Settings::kTargetFlag, 1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFlag.t2", float, true, planeGet(Settings::kTargetFlag, 2),
                              PlaneSetter(Settings::kTargetFlag, 2), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFlagRadius", float, true,
                              planeGet(Settings::kTargetFlagRadius, 0), PlaneSetter(Settings::kTargetFlagRadius, 0),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFlagRadius.t1", float, true,
                              planeGet(Settings::kTargetFlagRadius, 1), PlaneSetter(Settings::kTargetFlagRadius, 1),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planeTargetFlagRadius.t2", float, true,
                              planeGet(Settings::kTargetFlagRadius, 2), PlaneSetter(Settings::kTargetFlagRadius, 2),
                              "openbf2.console")

// ailog.plane 1 (default) = the [AI plane] sortie log lines (OpenBF2AiPlaneSortieLog.cpp and the AIDLL's
// returnCentre / pass lines); 0 = none of them. Counting goes on either way. Logging only.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ailog.plane", float, true, openbf2PlaneSortieLogEnabled() ? 1.0f : 0.0f,
                              PlaneLogSetter(), "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
