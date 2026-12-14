// [CHOSEN, not recovered] openbf2.sv.ai.bot.weaponKeyOnce <0/1>, default 1. An OpenBF2 extension, not
// a retail command. 1: a bot's weapon select key for the weapon it already holds does nothing. 0:
// retail, where it switches the fire mode on every tick the key is held.
// docs/retail-fixes.md: "A bot's weapon key selects once". Dedicated-server image only.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../IO/Console/Console.h"
#include "../GameLogic/BotWeaponKeyOnce.h"

#include <string>

namespace dice {
namespace hfe {

namespace {

int weaponKeyOnceGet()
{
    return botweaponkey::once() ? 1 : 0;
}

void weaponKeyOnceSet(int value)
{
    botweaponkey::once() = value != 0;
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.weaponKeyOnce", int, true, weaponKeyOnceGet(), weaponKeyOnceSet,
                              "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
