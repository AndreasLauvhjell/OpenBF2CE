// Object-module console bindings; ELF ModuleWorldObject.cpp initializer 0x087FA1F0.
// Directory placement follows the object subsystem [INFERRED].
#include "../../Core/ConsoleObjectMacro.h"
#include "ObjectManager.h"

namespace dice { namespace hfe { namespace world {
namespace {
const char* const kObjectConsoleTag = "world.object";
void consoleRefreshTerrainSampling() { objectManager->refreshTerrainSampling(); }
}

BF2_CONSOLE_OBJECT("Terrain", 2, 0)
// ConsoleClass27: ELF 0x087FA840; BF2.exe 0x00715BDB / dedicated PE 0x006D1410.
// The receiver is ObjectManager, slot +0x9C in all three original images.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(refreshTerrainSampling, consoleRefreshTerrainSampling,
                                   objectManager != 0, kObjectConsoleTag)

ConsoleObjectList& objectConsoleObjects()
{
    return consoleBindingList(kObjectConsoleTag);
}
} } }
