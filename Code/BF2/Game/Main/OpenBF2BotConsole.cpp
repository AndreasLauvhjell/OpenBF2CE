// [CHOSEN, not recovered] Personal mod: bot switches on the openbf2 console object that must work
// from the server settings files, which run before the AI module is loaded. The value goes into the
// settings repository; GameLogic::load reads it there. Dedicated-server image only.
//   openbf2.sv.ai.allowNsfwBots 0|1   (default 1)

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../Core/ConsoleObjectBase.h"
#include "../../Core/OpenBF2BotSettings.h"
#include "../../Core/SettingsRepostitory.h"

#include <string>

namespace dice {
namespace hfe {

namespace {

bool openBf2GetAllowNsfwBots()
{
    const bool fallback = true;
    return settings->boolGet(std::string(kAllowNsfwBotsSetting), fallback);
}

void openBf2SetAllowNsfwBots(bool allow)
{
    settings->boolSet(std::string(kAllowNsfwBotsSetting), allow);
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
// The tag of OpenBF2Console.cpp, so ModuleBF2 registers this binding with the other openbf2 ones.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.allowNsfwBots", bool, true, openBf2GetAllowNsfwBots(),
                              openBf2SetAllowNsfwBots, "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
