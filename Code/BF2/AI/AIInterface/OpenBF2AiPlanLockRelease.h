// [CHOSEN, not recovered] openbf2.sv.ai.bot.planLockRelease (docs/retail-fixes.md, "A bot with a plan
// lock and no plan gets a new plan"). The dedicated server publishes one block in the class manager
// the first time the switch is set (Game/Main/OpenBF2BotPlanLockConsole.cpp); the AI library reads it
// (AI/AIDLL/AI/AIBotBehaviour/BotPlanLockRelease.h). Without the block the default applies.

#ifndef AI_AIINTERFACE_OPENBF2AIPLANLOCKRELEASE_H
#define AI_AIINTERFACE_OPENBF2AIPLANLOCKRELEASE_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the block.
static const char* const kOpenBF2AiPlanLockReleaseName = "OpenBF2AiPlanLockRelease";

struct OpenBF2AiPlanLockRelease
{
    /// 0: retail, a lock with no plan stays. Anything else: it is released.
    float on;
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AIPLANLOCKRELEASE_H
