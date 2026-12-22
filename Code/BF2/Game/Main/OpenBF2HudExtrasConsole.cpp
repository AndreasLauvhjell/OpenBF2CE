// [CHOSEN, not recovered] Client console properties openbf2.hud.squad.vehicleIcon,
// openbf2.hud.map.newPlayerBlink and openbf2.hud.chat.commanderOnlyYellow (Menu/HudExtrasSettings.h).
// Not a recovered Battlefield 2 1.50 command. Client images only; the dedicated server does not
// register them. A separate translation unit with its own list, so it does not depend on the rest of
// openbf2.* (same pattern as Game/Main/OpenBF2ChatFontConsole.cpp on the SDF branch).

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../Menu/HudExtrasSettings.h"

namespace dice {
namespace hfe {

namespace {
const char* const kHudExtrasConsoleTag = "openbf2.hudextras.console";
}

// Access 1, so the typed in-game console can use them.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.hud.squad.vehicleIcon <0|1>: 1 (default) = a passenger shows the icon of the vehicle he rides in
// the squad list, and a picked passenger lights up his vehicle on the map. 0 = retail (empty column, the
// vehicle is coloured by its owner only).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.squad.vehicleIcon", bool, true, menu::hud_extras::passengerVehicleIcon(),
                              menu::hud_extras::setPassengerVehicleIcon, kHudExtrasConsoleTag)
// openbf2.hud.map.newPlayerBlink <0|1>: 1 (default) = a newly picked player blinks fast white on the map for
// two seconds. 0 = retail (steady white at once).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.map.newPlayerBlink", bool, true, menu::hud_extras::newPlayerBlink(),
                              menu::hud_extras::setNewPlayerBlink, kHudExtrasConsoleTag)
// openbf2.hud.chat.commanderOnlyYellow <0|1>: 1 (default) = an enemy commander's chat name has the normal
// enemy colours; only the own team's commander is yellow. 0 = retail (every commander yellow).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.chat.commanderOnlyYellow", bool, true, menu::hud_extras::commanderOnlyYellow(),
                              menu::hud_extras::setCommanderOnlyYellow, kHudExtrasConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2HudExtrasConsoleObjects()
{
    return consoleBindingList(kHudExtrasConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
