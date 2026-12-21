// [CHOSEN, not recovered] Personal mod: bot ladder test switches on the openbf2 console object.
// The values go into the settings repository, so they work from the server settings files, which
// run before the AI module is loaded. Dedicated-server image only.
//   openbf2.sv.ai.bot.ladderTest 0|1          (default 0, vanilla)
//   openbf2.sv.ai.bot.ladderTestKit <kit>     (default 1 = sniper, -1 = every kit)
//   openbf2.sv.ai.bot.ladderTestHold <seconds> (default 20)

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../Core/ConsoleObjectBase.h"
#include "../../Core/OpenBF2LadderSettings.h"
#include "../../Core/SettingsRepostitory.h"

#include <string>

namespace dice {
namespace hfe {

namespace {

int openBf2GetLadderTest()
{
    const int fallback = 0;
    return settings->intGet(std::string(kLadderTestSetting), fallback);
}

void openBf2SetLadderTest(int value)
{
    settings->intSet(std::string(kLadderTestSetting), value);
}

int openBf2GetLadderTestKit()
{
    return settings->intGet(std::string(kLadderTestKitSetting), kLadderTestKitDefault);
}

void openBf2SetLadderTestKit(int value)
{
    settings->intSet(std::string(kLadderTestKitSetting), value);
}

float openBf2GetLadderTestHold()
{
    return settings->floatGet(std::string(kLadderTestHoldSetting), kLadderTestHoldDefault);
}

void openBf2SetLadderTestHold(float value)
{
    settings->floatSet(std::string(kLadderTestHoldSetting), value);
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
// The tag of OpenBF2Console.cpp, so ModuleBF2 registers these bindings with the other openbf2 ones.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.ladderTest", int, true, openBf2GetLadderTest(),
                              openBf2SetLadderTest, "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.ladderTestKit", int, true, openBf2GetLadderTestKit(),
                              openBf2SetLadderTestKit, "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.ladderTestHold", float, true, openBf2GetLadderTestHold(),
                              openBf2SetLadderTestHold, "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
