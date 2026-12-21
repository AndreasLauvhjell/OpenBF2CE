// [CHOSEN, not recovered] openbf2.sv.ai.bot.rocketSteerStop <0|1>, default 1. An OpenBF2 extension,
// not a retail command. A bot steering a wire-guided rocket stops once the rocket no longer approaches
// the target, instead of turning round after it. 0: retail. docs/retail-fixes.md: "A bot stops steering
// a wire-guided rocket that has passed its target". Dedicated-server image only.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiRocketSteerStop.h"
#include "../../Core/ClassManager.h"
#include "../../IO/Console/Console.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

OpenBF2AiRocketSteerStop& rocketSteerBlock()
{
    static OpenBF2AiRocketSteerStop block = { 1.0f };
    return block;
}

float rocketSteerStopGet()
{
    return rocketSteerBlock().on;
}

void rocketSteerStopSet(float value)
{
    rocketSteerBlock().on = value != 0.0f ? 1.0f : 0.0f;
    static bool published = false;
    if (!published && classManager)
    {
        classManager->registerSimpleSingleton(std::string(kOpenBF2AiRocketSteerStopName), &rocketSteerBlock());
        published = true;
    }
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.rocketSteerStop", float, true, rocketSteerStopGet(),
                              rocketSteerStopSet, "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
