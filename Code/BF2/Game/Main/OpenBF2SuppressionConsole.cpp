// [CHOSEN, not recovered] Console switches of suppression (Game/Common/Suppression.h). Not recovered Battlefield 2
// 1.50 commands.
//   dedicated server: openbf2.sv.suppression.fillScale <0..5>   how fast meters fill; every gain is multiplied by it
//   client:           openbf2.suppression.effectScale <0..2>    strength of the blur, darkening and sound; 0 = none
//                     openbf2.suppression.sound <file>          sound that loops with the meter; blank or none = silent
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/BuildConfig.h"
#include "../../Core/ConsoleObjectMacro.h"
#include "../Common/Suppression.h"

#include <string>

namespace dice {
namespace hfe {

namespace {
const char* const kSuppressionConsoleTag = "openbf2.suppression.console";
}

// Access 1, so the typed in-game console can use it. The object is plain "openbf2".
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

#if DEDICATED
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.suppression.fillScale", float, true, ::dice::hfe::suppression::fillScale(),
                              ::dice::hfe::suppression::setFillScale, kSuppressionConsoleTag)
#else
BF2_CONSOLE_PROPERTY_FN_NAMED("suppression.effectScale", float, true, ::dice::hfe::suppression::effectScale(),
                              ::dice::hfe::suppression::setEffectScale, kSuppressionConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("suppression.sound", std::string, true, ::dice::hfe::suppression::soundFile(),
                              ::dice::hfe::suppression::setSoundFile, kSuppressionConsoleTag)
#endif

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2SuppressionConsoleObjects()
{
    return consoleBindingList(kSuppressionConsoleTag);
}

} // namespace hfe
} // namespace dice
