// [CHOSEN, not recovered] Client console property openbf2.controls.crouchToggle
// (Game/GameClient/CrouchToggle.h). Not a recovered Battlefield 2 1.50 command. Client images only;
// the dedicated server does not register it.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../GameClient/CrouchToggle.h"

namespace dice {
namespace hfe {

namespace {
const char* const kCrouchToggleConsoleTag = "openbf2.crouchtoggle.console";
}

// Access 1, so the typed in-game console can use it. The object is plain "openbf2": the console
// splits an object name at the first dot.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.controls.crouchToggle 0/1: one press of the crouch key toggles crouch (1) or crouch is
// held only while the key is down (0, retail).
BF2_CONSOLE_PROPERTY_FN_NAMED("controls.crouchToggle", bool, true, crouch_toggle::enabled(),
                              crouch_toggle::setEnabled, kCrouchToggleConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2CrouchToggleConsoleObjects()
{
    return consoleBindingList(kCrouchToggleConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
