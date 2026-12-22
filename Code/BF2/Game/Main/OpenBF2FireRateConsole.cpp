// [CHOSEN, not recovered] Console commands of the live fire-rate changes
// (Game/Objects/Weapons/FireComponents/FireRateOverrides.h). Not recovered Battlefield 2 1.50 commands.
//
// openbf2.sv.fireRate and openbf2.sv.fireRateReset are registered in every image but act only on a
// server (dedicated or listen host); OpenBF2 clients get the changes over the extension channel.
// openbf2.fireRateInfo works on both sides. openbf2.stats.fireRate exists in client images only.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"
#include "../Objects/Weapons/FireComponents/FireRateOverrides.h"

#include <string>

namespace dice {
namespace hfe {

namespace {
const char* const kFireRateConsoleTag = "openbf2.firerate.console";
}

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.sv.fireRate <weapon> <rpm> [all|single|burst|auto|<position>]: changes a weapon's rate now.
BF2_CONSOLE_METHOD_2_3_RET_ACTIVE(sv.fireRate, firerateoverrides::serverSetCommand, std::string, true,
                                  std::string, int, std::string, std::string("all"), kFireRateConsoleTag)

// openbf2.sv.fireRateReset <weapon|all>: back to the rates the weapon files set.
BF2_CONSOLE_METHOD_1_RET_ACTIVE(sv.fireRateReset, firerateoverrides::serverResetCommand, std::string, true,
                                std::string, kFireRateConsoleTag)

// openbf2.fireRateInfo <weapon>: the fire-rate list, each entry's rate and the live changes.
BF2_CONSOLE_METHOD_1_RET_ACTIVE(fireRateInfo, firerateoverrides::infoCommand, std::string, true,
                                std::string, kFireRateConsoleTag)

#if !DEDICATED
// openbf2.stats.fireRate 0/1: 1 starts measuring the local player's shots; openbf2.fireRateStats shows them.
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.fireRate", bool, true, firerateoverrides::statsOverlay(),
                              firerateoverrides::setStatsOverlay, kFireRateConsoleTag)

// openbf2.fireRateStats: weapon, mode, set rate and measured rate of the local player (needs stats.fireRate 1).
BF2_CONSOLE_METHOD_0_RET_ACTIVE(fireRateStats, firerateoverrides::statsCommand, std::string, true,
                                kFireRateConsoleTag)
#endif

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2FireRateConsoleObjects()
{
    return consoleBindingList(kFireRateConsoleTag);
}

} // namespace hfe
} // namespace dice
