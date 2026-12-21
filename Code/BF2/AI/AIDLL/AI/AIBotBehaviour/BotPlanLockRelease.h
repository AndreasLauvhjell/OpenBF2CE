// [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, "A bot with a plan lock and no plan gets a
// new plan"). Used by BotBehaviour::generatePlan only.

#ifndef AI_AIDLL_AI_AIBOTBEHAVIOUR_BOTPLANLOCKRELEASE_H
#define AI_AIDLL_AI_AIBOTBEHAVIOUR_BOTPLANLOCKRELEASE_H

#include "../../../AIInterface/OpenBF2AiPlanLockRelease.h"
#include "../../../../Core/ClassManager.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {

inline bool planLockReleaseOn()
{
    static const OpenBF2AiPlanLockRelease* block = 0;
    if (!block && classManager)
        block = static_cast<const OpenBF2AiPlanLockRelease*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiPlanLockReleaseName)));
    return !block || block->on != 0.0f;
}

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOUR_BOTPLANLOCKRELEASE_H
