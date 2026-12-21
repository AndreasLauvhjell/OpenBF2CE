// [CHOSEN, not recovered] openbf2.sv.ai.bot.planLockRelease <0|1>, default 1. An OpenBF2 extension,
// not a retail command. A bot whose plan lock is set while it has no plan gets the lock released, so
// it can plan again. 0: retail. docs/retail-fixes.md: "A bot with a plan lock and no plan gets a new
// plan". Dedicated-server image only.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiPlanLockRelease.h"
#include "../../Core/ClassManager.h"
#include "../../IO/Console/Console.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

OpenBF2AiPlanLockRelease& planLockBlock()
{
    static OpenBF2AiPlanLockRelease block = { 1.0f };
    return block;
}

float planLockReleaseGet()
{
    return planLockBlock().on;
}

void planLockReleaseSet(float value)
{
    planLockBlock().on = value != 0.0f ? 1.0f : 0.0f;
    static bool published = false;
    if (!published && classManager)
    {
        classManager->registerSimpleSingleton(std::string(kOpenBF2AiPlanLockReleaseName), &planLockBlock());
        published = true;
    }
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.planLockRelease", float, true, planLockReleaseGet(),
                              planLockReleaseSet, "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
