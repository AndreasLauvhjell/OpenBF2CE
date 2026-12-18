// Portal console properties; ELF ModuleWorldObjTemplPortal.cpp initializer 0x087FAE10.
// Directory placement follows the portal subsystem [INFERRED].
#include "../../../Core/ConsoleObjectMacro.h"
#include "PortalManager.h"

namespace dice { namespace hfe { namespace world {
namespace {
const char* const kObjTemplPortalConsoleTag = "world.objTemplPortal";
PortalManager* consolePortalManager() { return static_cast<PortalManager*>(portalManager); }
}

BF2_CONSOLE_OBJECT("Portal", 2, 0)
// ConsoleClass30/31: ELF 0x087FB790/0x087FBD10; BF2.exe 0x00715EBB/0x00715FEC.
BF2_CONSOLE_PROPERTY(showStats, bool, consolePortalManager(),
                     setShowStats, getShowStats, kObjTemplPortalConsoleTag)
BF2_CONSOLE_PROPERTY(debugLevel, int, consolePortalManager(),
                     setDebugLevel, getDebugLevel, kObjTemplPortalConsoleTag)

ConsoleObjectList& objTemplPortalConsoleObjects()
{
    return consoleBindingList(kObjTemplPortalConsoleTag);
}
} } }
