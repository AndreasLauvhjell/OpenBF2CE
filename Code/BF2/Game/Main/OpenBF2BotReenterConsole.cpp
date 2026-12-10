// [CHOSEN, not recovered] openbf2.sv.ai.bot.reenterDelay <seconds>, default 15. An OpenBF2 extension,
// not a retail command. A bot that chose to get out of a vehicle or emplacement does not pick the same
// one again for this long. 0: retail. docs/retail-fixes.md: "A bot does not climb straight back into
// the seat it left". Dedicated-server image only.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiReenterDelay.h"
#include "../../Core/ClassManager.h"
#include "../../IO/Console/Console.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

OpenBF2AiReenterDelay& reenterBlock()
{
    static OpenBF2AiReenterDelay block = { kOpenBF2AiReenterDelayDefault };
    return block;
}

float reenterDelayGet()
{
    return reenterBlock().seconds;
}

void reenterDelaySet(float value)
{
    reenterBlock().seconds = value > 0.0f ? value : 0.0f;
    static bool published = false;
    if (!published && classManager)
    {
        classManager->registerSimpleSingleton(std::string(kOpenBF2AiReenterDelayName), &reenterBlock());
        published = true;
    }
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.reenterDelay", float, true, reenterDelayGet(), reenterDelaySet,
                              "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
