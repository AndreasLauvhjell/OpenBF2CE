// [CHOSEN, not recovered] Console switches of the visible deviation (recoil based deviation). Not
// recovered Battlefield 2 1.50 commands. Client: openbf2.deviation.* and openbf2.weapon.preset.
// Dedicated server: openbf2.sv.deviation.* and openbf2.sv.weapon.preset (rcon exec).
//
// Client and server both run the simulation and use no network channel here: set the same values on
// both. The values are described in Core/DeviationVisibleSettings.h.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/DeviationVisibleSettings.h"
#include "../../IO/Console/Console.h"

#include <string>

namespace dice {
namespace hfe {

namespace {

const char* const kDeviationConsoleTag = "openbf2.deviation.console";

void setVisible(bool on) { deviation_visible::value().visible = on; }
void setHoldRemovesAll(bool on) { deviation_visible::value().holdRemovesAll = on; }
void setMaxSway(float degrees)
{
    deviation_visible::value().maxSway = deviation_visible::clampValue(degrees, deviation_visible::kLargestSway);
}
void setSwayScale(float scale)
{
    deviation_visible::value().swayScale = deviation_visible::clampValue(scale, deviation_visible::kLargestScale);
}
void setKickScale(float scale)
{
    deviation_visible::value().kickScale = deviation_visible::clampValue(scale, deviation_visible::kLargestScale);
}
void setKickSmooth(float seconds)
{
    deviation_visible::value().kickSmooth =
        deviation_visible::clampValue(seconds, deviation_visible::kLargestSmooth);
}
void setSprayScale(float scale)
{
    deviation_visible::value().sprayScale = deviation_visible::clampValue(scale, deviation_visible::kLargestScale);
}
void setRatio(float ratio)
{
    // Whole hundredths, so server and client always agree on the same number.
    const float clamped = deviation_visible::clampValue(ratio, 1.0f);
    deviation_visible::value().ratio = static_cast<float>(static_cast<int>(clamped * 100.0f + 0.5f)) * 0.01f;
}

std::string presetGet() { return deviation_visible::presetName(); }
void presetSet(const std::string& name)
{
    if (!deviation_visible::applyPreset(name) && io::mainConsole)
        io::mainConsole->output("weapon.preset: still, truefreeaim, dream or default");
}

} // anonymous namespace

// Access 1, so the typed in-game console can use it. The object is plain "openbf2": the console
// splits an object name at the first dot.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

#if DEDICATED
#define BF2_DEVIATION_NAME(name) "sv." name
#else
#define BF2_DEVIATION_NAME(name) name
#endif

BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("deviation.visible"), bool, true,
                              deviation_visible::value().visible, setVisible, kDeviationConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("deviation.toRecoilRatio"), float, true,
                              deviation_visible::value().ratio, setRatio, kDeviationConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("deviation.kickScale"), float, true,
                              deviation_visible::value().kickScale, setKickScale, kDeviationConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("deviation.kickSmooth"), float, true,
                              deviation_visible::value().kickSmooth, setKickSmooth, kDeviationConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("deviation.sprayScale"), float, true,
                              deviation_visible::value().sprayScale, setSprayScale, kDeviationConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("deviation.swayScale"), float, true,
                              deviation_visible::value().swayScale, setSwayScale, kDeviationConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("deviation.maxSway"), float, true,
                              deviation_visible::value().maxSway, setMaxSway, kDeviationConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("deviation.holdRemovesAll"), bool, true,
                              deviation_visible::value().holdRemovesAll, setHoldRemovesAll,
                              kDeviationConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_DEVIATION_NAME("weapon.preset"), std::string, true, presetGet(),
                              presetSet, kDeviationConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2DeviationConsoleObjects()
{
    return consoleBindingList(kDeviationConsoleTag);
}

} // namespace hfe
} // namespace dice
