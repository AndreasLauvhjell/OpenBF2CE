// [CHOSEN, not recovered] Client settings file runner. See ClientSettingsFile.h.

#include "ClientSettingsFile.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include <cstdio>
#include <string>

namespace dice {
namespace hfe {
namespace client_settings_file {

void run()
{
#if !DEDICATED
    const std::string path = settings->stringGet(std::string("GSModDirectory"), std::string("mods/bf2"))
        + "/settings/openbf2-clientsettings.con";
    if (!io::fileManager->fileExists(path))
        return;
    // Same call pattern as the server settings file (NetTuning.cpp).
    const bool useRelative = io::mainConsole->getUseRelativePaths();
    io::mainConsole->setUseRelativePaths(false);
    std::string out;
    io::mainConsole->runFullAccess(path, "", "", "", "", "", "", "", "", out);
    io::mainConsole->setUseRelativePaths(useRelative);
    std::fprintf(stderr, "[openbf2] loaded %s\n", path.c_str());
#endif
}

} // namespace client_settings_file
} // namespace hfe
} // namespace dice
