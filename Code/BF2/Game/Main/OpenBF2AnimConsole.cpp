// [CHOSEN, not recovered] Console switch of the prone get-up retail fix
// (Animation/BoneAnimation/ProneTransitionFix.h). Not a recovered Battlefield 2 1.50 command.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Animation/BoneAnimation/ProneTransitionFix.h"
#include "../../Animation/BoneAnimation/ZoomSpringGuard.h"

namespace dice {
namespace hfe {

namespace {
const char* const kAnimConsoleTag = "openbf2.anim.console";
}

// Access 1, so the typed in-game console can use it. The object is plain "openbf2": the console
// splits an object name at the first dot.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 0/1: get up from prone without the new pose flashing first, or as retail (0). Client default 1,
// dedicated server default 0.
#if DEDICATED
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.anim.proneTransitionFix", bool, true,
                              ::dice::anim::prone_transition::enabled(),
                              ::dice::anim::prone_transition::setEnabled, kAnimConsoleTag)
#else
BF2_CONSOLE_PROPERTY_FN_NAMED("anim.proneTransitionFix", bool, true,
                              ::dice::anim::prone_transition::enabled(),
                              ::dice::anim::prone_transition::setEnabled, kAnimConsoleTag)
#endif

// 0/1: the zoomed weapon spring's weight stays within range (1, default) or is the retail formula (0).
// Client only: the weight is a view effect of the local player.
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN_NAMED("zoom.safeSpring", bool, true,
                              ::dice::anim::zoom_spring::enabled(),
                              ::dice::anim::zoom_spring::setEnabled, kAnimConsoleTag)
#endif

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2AnimConsoleObjects()
{
    return consoleBindingList(kAnimConsoleTag);
}

} // namespace hfe
} // namespace dice
