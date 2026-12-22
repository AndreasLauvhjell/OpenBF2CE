// [CHOSEN, not recovered] Console switch of the zoomed weapon spring guard
// (Animation/BoneAnimation/ZoomSpringGuard.h, docs/retail-fixes.md). Not a recovered Battlefield 2 1.50
// command. Client image only: the guard is a view effect of the local player.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*
// (Game/Main/OpenBF2Console.cpp is dedicated-server only).

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../Animation/BoneAnimation/ZoomSpringGuard.h"

namespace dice {
namespace hfe {

namespace {
const char* const kZoomConsoleTag = "openbf2.zoom.console";
}

// Access 1, so the typed in-game console can use it. The object is plain "openbf2": the console
// splits an object name at the first dot.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 0/1: the zoomed weapon spring's weight stays within range (1, default) or is the retail formula (0).
BF2_CONSOLE_PROPERTY_FN_NAMED("zoom.safeSpring", bool, true,
                              ::dice::anim::zoom_spring::enabled(),
                              ::dice::anim::zoom_spring::setEnabled, kZoomConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ZoomConsoleObjects()
{
    return consoleBindingList(kZoomConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
