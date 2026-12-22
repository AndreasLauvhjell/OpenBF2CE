// [CHOSEN, not recovered] Client console properties openbf2.hud.minimapBake* (Menu/MinimapBake.h). Not a
// recovered Battlefield 2 1.50 command. Client images only; the dedicated server does not register them.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../Menu/MinimapBake.h"

namespace dice {
namespace hfe {

namespace {
const char* const kMinimapBakeConsoleTag = "openbf2.minimapbake.console";
}

// Access 1, so the typed in-game console can use them.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.hud.minimapBake <0|1>: 1 shows a top-down picture of the loaded level, rendered once per map,
// instead of the shipped ingameMap texture. Default 0.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.minimapBake", int, true, hud::minimap_bake::enabled(),
                              hud::minimap_bake::setEnabled, kMinimapBakeConsoleTag)
// openbf2.hud.minimapBake.size <n>: 1024, 2048 or 4096 (default 4096, four 2048 tiles stitched).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.minimapBake.size", int, true, hud::minimap_bake::size(),
                              hud::minimap_bake::setSize, kMinimapBakeConsoleTag)
// openbf2.hud.minimapBake.cache <0|1>: 1 (default) reuses the cached file of an earlier session.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.minimapBake.cache", int, true, hud::minimap_bake::cache(),
                              hud::minimap_bake::setCache, kMinimapBakeConsoleTag)
// openbf2.hud.minimapBake.height <m>: camera height in metres, 0 (default) = highest terrain + 50 m.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.minimapBake.height", int, true, hud::minimap_bake::height(),
                              hud::minimap_bake::setHeight, kMinimapBakeConsoleTag)
// openbf2.hud.minimapBake.rebake 1: bake the current map again now. Reads back 0.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.minimapBake.rebake", int, true, hud::minimap_bake::rebakeRequested(),
                              hud::minimap_bake::setRebakeRequested, kMinimapBakeConsoleTag)
// openbf2.hud.minimapBake.log <0|1>: print what the bake does to the console.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.minimapBake.log", int, true, hud::minimap_bake::logEnabled(),
                              hud::minimap_bake::setLogEnabled, kMinimapBakeConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2MinimapBakeConsoleObjects()
{
    return consoleBindingList(kMinimapBakeConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
