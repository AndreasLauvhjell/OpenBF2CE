// [CHOSEN, not recovered] Console properties of the porthole seats (Game/Objects/Game/
// PortholeSettings.h). Not a recovered Battlefield 2 1.50 command.
//
// Registered in every image, so a dedicated server and a listen host both read it. A separate
// translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"
#include "../Objects/Game/PortholeSettings.h"

namespace dice {
namespace hfe {

namespace {
const char* const kPortholeConsoleTag = "openbf2.porthole.console";

} // namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.sv.porthole.botAimFix 0/1: default 1. 0 lets the bots' firing check turn a porthole
// seat's camera base by the AI dof offset, as for every other seat. Takes effect at once.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.porthole.botAimFix", bool, true, porthole_settings::botAimFix(),
                              porthole_settings::setBotAimFix, kPortholeConsoleTag)

// openbf2.sv.porthole.botSightArc 0/1: default 1. A bot in a porthole seat sees everything inside
// the port's look limits, wherever it looks; terrain and objects still block. 0 keeps the view
// frustum of every other seat. Takes effect at once.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.porthole.botSightArc", bool, true, porthole_settings::botSightArc(),
                              porthole_settings::setBotSightArc, kPortholeConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2PortholeConsoleObjects()
{
    return consoleBindingList(kPortholeConsoleTag);
}

} // namespace hfe
} // namespace dice
