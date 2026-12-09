// [CHOSEN, not recovered] Console properties of the bullet fly-by sphere (Physics/FlyBySettings.h). Not
// recovered Battlefield 2 1.50 commands.
//
// openbf2.sv.flyBy.radius is registered in every image, so a dedicated server and a listen host (a
// client that hosts) both read it. openbf2.flyBy.fromHead exists in client images only. A client sets
// it from the mod's settings/openbf2-clientsettings.con (Game/Main/ClientSettingsFile.h) or the console.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Physics/FlyBySettings.h"

namespace dice {
namespace hfe {

namespace {
const char* const kFlyByConsoleTag = "openbf2.flyby.console";
}

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.sv.flyBy.radius <metres>: radius of the fly-by sphere on this server, default 2 (retail),
// 0 = no fly-by sound, at most 100. OpenBF2 clients get it over the extension channel.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.flyBy.radius", int, true, flyby::serverRadius(),
                              flyby::setServerRadius, kFlyByConsoleTag)

#if !DEDICATED
// openbf2.flyBy.fromHead 0/1: centre the fly-by sphere on the soldier camera instead of the origin.
BF2_CONSOLE_PROPERTY_FN_NAMED("flyBy.fromHead", bool, true, flyby::client().fromHead,
                              flyby::setFromHead, kFlyByConsoleTag)
#endif

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2FlyByConsoleObjects()
{
    return consoleBindingList(kFlyByConsoleTag);
}

} // namespace hfe
} // namespace dice
