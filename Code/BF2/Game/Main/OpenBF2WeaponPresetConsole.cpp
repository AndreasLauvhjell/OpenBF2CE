// [CHOSEN, not recovered] The one weapon handling preset command. Not a recovered Battlefield 2 1.50 command.
//   client:           openbf2.weapon.preset <word>      sets the deviation values and the free aim values
//   dedicated server: openbf2.sv.weapon.preset <word>   sets the deviation values (rcon exec)
// Words: still, truefreeaim, dream, default. The server and the client take the same list and print the same
// message for an unknown word. Each side runs the same simulation, so type the same word on both.
//
// Owner of the word list: Core/DeviationVisibleSettings.h (applyPreset). Free aim (client only) follows with
// the same word. Presets write only console values. Win order: a value typed after the preset > a weapon's
// tweak line > the preset > the code default.
//
// A separate translation unit with its own list (R4 of the weapon handling combination design). It exists so
// that the two branches that each had their own `weapon.preset` do not register the same name twice.

#include "../../Core/BuildConfig.h"
#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/DeviationVisibleSettings.h"
#include "../../IO/Console/Console.h"
#if !DEDICATED
#include "BF2FreeAim.h"
#endif

#include <string>

namespace dice {
namespace hfe {

namespace {

const char* const kWeaponPresetConsoleTag = "openbf2.weaponpreset.console";

std::string presetGet() { return deviation_visible::presetName(); }

void presetSet(const std::string& name)
{
    // The deviation list decides which words exist. "ro2", a free aim only alias, is not a word here.
    if (!deviation_visible::applyPreset(name))
    {
        if (io::mainConsole)
            io::mainConsole->output("weapon.preset: still, truefreeaim, dream or default");
        return;
    }
#if !DEDICATED
    // Same word, so both lists stay in step. A refusal here would mean the two word lists differ.
    if (!::dice::hfe::freeaim::setPreset(name) && io::mainConsole)
        io::mainConsole->output("weapon.preset: free aim does not know this word");
#endif
}

} // namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

#if DEDICATED
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.weapon.preset", std::string, true, presetGet(), presetSet,
                              kWeaponPresetConsoleTag)
#else
BF2_CONSOLE_PROPERTY_FN_NAMED("weapon.preset", std::string, true, presetGet(), presetSet,
                              kWeaponPresetConsoleTag)
#endif

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2WeaponPresetConsoleObjects()
{
    return consoleBindingList(kWeaponPresetConsoleTag);
}

} // namespace hfe
} // namespace dice
