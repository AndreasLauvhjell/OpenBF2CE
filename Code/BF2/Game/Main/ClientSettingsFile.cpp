// [CHOSEN, not recovered] Client settings file runner. See ClientSettingsFile.h.

#include "ClientSettingsFile.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include <string>

namespace dice {
namespace hfe {
namespace client_settings_file {

void run()
{
    // Same call pattern as the server's openbf2.con run (GameServer.cpp): relative paths off, full access.
    const std::string path =
        settings->stringGet(std::string("GSModDirectory"), std::string("mods/bf2")) + "/settings/openbf2settings.con";
    if (!io::fileManager->fileExists(path))
        return;
    const bool useRelative = io::mainConsole->getUseRelativePaths();
    io::mainConsole->setUseRelativePaths(false);
    std::string out;
    io::mainConsole->runFullAccess(path, "", "", "", "", "", "", "", "", out);
    io::mainConsole->setUseRelativePaths(useRelative);
}

} // namespace client_settings_file
} // namespace hfe
} // namespace dice
