// [CHOSEN, not recovered] Client settings file runner and writer. See ClientSettingsFile.h.

#include "ClientSettingsFile.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Core/StringUtil.h"
#include "../../Core/TempClientSettingsLog.h"   // [TEMP] client settings log
#include "../../IO/Console/Console.h"
#include "../../IO/File/FileManager.h"
#include <cstdio>
#include <string>
#include <sstream>
#include <vector>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

namespace dice {
namespace hfe {
namespace client_settings_file {

namespace {

// The settings the menu may read and store.
const char* const kMenuSettings[] = {
    "effects.redblood",
    "effects.groundblood",
    "hud.3d.iconScale",
    "hud.3d.nametag.textScale",
    "input.rawMouse",
    "audio.radioVolume",
};

bool isMenuSetting(const std::string& name)
{
    for (std::size_t i = 0; i < sizeof(kMenuSettings) / sizeof(kMenuSettings[0]); ++i)
        if (name == kMenuSettings[i])
            return true;
    return false;
}

std::string modDirectory()
{
    return settings->stringGet(std::string("GSModDirectory"), std::string("mods/bf2"));
}

std::string settingsPath()
{
    return modDirectory() + "/settings/openbf2-clientsettings.con";
}

std::string trimmed(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return std::string();
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

// Same call pattern as the server's openbf2.con run (GameServer.cpp): relative paths off, full access.
void runFile(const std::string& path)
{
    const bool exists = io::fileManager->fileExists(path);
    if (tempclientsettings::on())
        tempclientsettings::write("file path=%s exists=%d", path.c_str(), exists ? 1 : 0);
    if (!exists)
        return;
    // Same call pattern as the server settings file (NetTuning.cpp).
    const bool useRelative = io::mainConsole->getUseRelativePaths();
    io::mainConsole->setUseRelativePaths(false);
    std::string out;
    io::mainConsole->runFullAccess(path, "", "", "", "", "", "", "", "", out);
    io::mainConsole->setUseRelativePaths(useRelative);
    std::fprintf(stderr, "[openbf2] loaded %s\n", path.c_str());
}

// Replaces every line that sets `command`, or appends one. Other lines keep their bytes.
bool storeLine(const std::string& command, const std::string& value)
{
    const std::string path = settingsPath();
    std::string content;
    if (std::FILE* const in = std::fopen(path.c_str(), "rb"))
    {
        char buffer[4096];
        std::size_t count;
        while ((count = std::fread(buffer, 1, sizeof(buffer), in)) != 0)
            content.append(buffer, count);
        const bool failed = std::ferror(in) != 0;
        std::fclose(in);
        if (failed)
            return false;   // never rewrite a file that was only partly read
    }

    const std::string line = command + " " + value;
    std::string result;
    bool replaced = false;
    for (std::size_t start = 0; start < content.size(); )
    {
        std::size_t end = content.find('\n', start);
        const std::size_t next = end == std::string::npos ? content.size() : end + 1;
        if (end == std::string::npos)
            end = content.size();
        if (end > start && content[end - 1] == '\r')
            --end;
        std::istringstream tokens(content.substr(start, end - start));
        std::string first;
        tokens >> first;
        if (compareIgnoreCase(first.c_str(), command.c_str()) == 0)
        {
            result += line;
            result.append(content, end, next - end);
            replaced = true;
        }
        else
            result.append(content, start, next - start);
        start = next;
    }
    if (!replaced)
    {
        if (!result.empty() && result[result.size() - 1] != '\n')
            result += "\r\n";
        result += line + "\r\n";
    }

    const std::string directory = modDirectory() + "/settings";
#ifdef _WIN32
    ::_mkdir(directory.c_str());          // fails harmlessly when it exists
#else
    ::mkdir(directory.c_str(), 0777);
#endif
    std::FILE* const out = std::fopen(path.c_str(), "wb");
    if (!out)
        return false;
    const bool written = std::fwrite(result.data(), 1, result.size(), out) == result.size();
    return std::fclose(out) == 0 && written;
}

} // namespace

void run()
{
#if !DEDICATED
    runFile(settingsPath());
#endif
}

std::string menuValue(const std::string& name)
{
    if (!isMenuSetting(name))
        return std::string();
    std::string out;
    io::mainConsole->executeLine("openbf2." + name, out, false, false, false, false, true);
    const std::string value = trimmed(out);
    if (tempclientsettings::on())
        tempclientsettings::write("menu get openbf2.%s -> '%s'", name.c_str(), value.c_str());
    return value;
}

bool setMenuValue(const std::string& name, const std::string& value)
{
    if (!isMenuSetting(name) || value.empty() || value.find_first_of("\r\n") != std::string::npos)
        return false;
    const std::string command = "openbf2." + name;
    std::string out;
    io::mainConsole->executeLine(command + " " + value, out, false, false, false, false, true);
    const bool stored = storeLine(command, value);
    if (tempclientsettings::on())
        tempclientsettings::write("menu set %s %s stored=%d console='%s'", command.c_str(),
                                  value.c_str(), stored ? 1 : 0, trimmed(out).c_str());
    return stored;
}

} // namespace client_settings_file
} // namespace hfe
} // namespace dice
