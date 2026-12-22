// [CHOSEN, not recovered] See WaterFlowAutoLoad.h.
#include "WaterFlowAutoLoad.h"

#include <cstdio>

#include "WaterFlow.h"
#include "../IO/Console/Console.h"
#include "../IO/File/FileManager.h"

namespace dice {
namespace hfe {
namespace world {
namespace water_flow {

namespace { bool g_autoLoad = false; }

bool autoLoadEnabled() { return g_autoLoad; }
void setAutoLoadEnabled(bool on) { g_autoLoad = on; }

void autoLoadForLevel(const std::string& levelPath)
{
    if (!g_autoLoad)
        return;
    clear();   // (clear also drops the template rows) a map change must not keep the volumes of the previous level
    const std::string path = levelPath + "/openbf2-water-flow.con";
    if (!io::fileManager->fileExists(path))
        return;
    // Same call pattern as the openbf2.con run in GameServer.cpp and ClientSettingsFile.cpp.
    const bool useRelative = io::mainConsole->getUseRelativePaths();
    io::mainConsole->setUseRelativePaths(false);
    std::string out;
    io::mainConsole->runFullAccess(path, "", "", "", "", "", "", "", "", out);
    io::mainConsole->setUseRelativePaths(useRelative);
    std::fprintf(stderr, "[openbf2.water.flowAutoLoad] %s: %d volume(s)\n", path.c_str(), count());
    std::fflush(stderr);
}

} // namespace water_flow
} // namespace world
} // namespace hfe
} // namespace dice
