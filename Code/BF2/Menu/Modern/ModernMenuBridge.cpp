// [CHOSEN, not recovered] Modern menu: the engine side. Connects the retail menu logic classes,
// ISwiffHost and the console with the RmlUi pages (ModernMenuUi.h).
#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(BF2_MODERN_MENU)

#include "ModernMenuBridge.h"
#include "ModernMenuUi.h"

#include "../ISwiffHost.h"
#include "../../Core/ClassManager.h"
#include "../../Core/SmartItf.h"               // classManager
#include "../../Core/ConsoleObjects.h"
#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Game/IGame.h"
#include "../../Game/LocalProfileManager.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Console/Console.h"

#include <windows.h>

#include <cstdio>
#include <cstdarg>

namespace dice { namespace hfe {

namespace modern { int& enabledSetting(); }

namespace modern {
namespace {

int  s_enabled = 0;            // openbf2.menu.modern
bool s_initDone = false;
bool s_failed = false;         // no device, font or page: stay on the classic menu

std::string executableDirectory()
{
    char path[MAX_PATH] = {};
    GetModuleFileNameA(0, path, MAX_PATH);
    std::string result(path);
    const size_t slash = result.find_last_of("\\/");
    return slash == std::string::npos ? std::string(".") : result.substr(0, slash);
}

// One log file beside the executable, started again on every run.
void logLine(const std::string& line)
{
    static bool started = false;
    static const std::string path = executableDirectory() + "\\modernmenu.log";
    if (FILE* file = std::fopen(path.c_str(), started ? "a" : "w"))
    {
        std::fprintf(file, "%s\n", line.c_str());
        std::fclose(file);
        started = true;
    }
}

ui::ISwiffHost* swiffHost()
{
    return static_cast<ui::ISwiffHost*>(classManager->getSingleton(std::string("SwiffHost")));
}

LocalProfile* currentProfile()
{
    IBase* manager = classManager->getSingleton(std::string("LocalProfileManager"));
    return manager ? static_cast<ILocalProfileManager*>(manager)->getCurrentProfile() : 0;
}

class GameBackend : public modernmenu::Backend
{
public:
    void quit() override
    {
        if (ui::ISwiffHost* host = swiffHost())
            host->requestQuit();
    }
    void resumeGame() override
    {
        if (ui::ISwiffHost* host = swiffHost())
        {
            MenuEvent event;
            event.type = 9;                            // close the menu
            host->pushEvent(event);
        }
    }
    void leaveGame() override
    {
        if (ui::ISwiffHost* host = swiffHost())
            host->requestShutdownGame();
    }
    void joinServer(const std::string& address, int port) override
    {
        if (ui::ISwiffHost* host = swiffHost())
        {
            host->setFlagEC4(false);                   // a resize leaves it set; join would refuse
            if (!host->joinServer(address, port, 29900))
                logLine("join refused: " + address);
        }
    }
    void startSinglePlayer(int index) override
    {
        ui::ISwiffHost* host = swiffHost();
        if (!host)
            return;
        std::vector<SwiffSinglePlayerLevel> levels;
        host->getSinglePlayerLevels(levels);
        for (const SwiffSinglePlayerLevel& level : levels)
            if (level.index == index)
            {
                host->setFlagEC4(false);
                host->requestHostServer(&level);
                return;
            }
    }
    void useClassicMenu() override { s_enabled = 0; }

    bool isGameRunning() override { return game != 0; }
    std::string playerName() override
    {
        const LocalProfile* profile = currentProfile();
        if (!profile)
            return std::string();
        return profile->nick.empty() ? profile->profileName : profile->nick;
    }
    std::vector<modernmenu::SinglePlayerEntry> singlePlayerLevels() override
    {
        std::vector<modernmenu::SinglePlayerEntry> result;
        if (ui::ISwiffHost* host = swiffHost())
        {
            std::vector<SwiffSinglePlayerLevel> levels;
            host->getSinglePlayerLevels(levels);
            for (const SwiffSinglePlayerLevel& level : levels)
                result.push_back({ level.index, level.name });
        }
        return result;
    }
    bool popMessage(std::string& out) override
    {
        ui::ISwiffHost* host = swiffHost();
        SwiffHostMessage message;
        if (!host || host->getMessageCount() <= 0 || !host->popLastMessage(message, true))
            return false;
        out = message.text;
        return true;
    }
    float loadingProgress() override
    {
        ui::ISwiffHost* host = swiffHost();
        return host ? host->getLoadingProgress() : 1.0f;
    }
    std::string loadingFile() override
    {
        ui::ISwiffHost* host = swiffHost();
        return host ? host->getLoadingRecordString() : std::string();
    }
    std::string serverName() override
    {
        ui::ISwiffHost* host = swiffHost();
        const std::string* name = host ? host->getServerNameString() : 0;
        return name ? *name : std::string();
    }
    void log(const std::string& line) override { logLine(line); }
};

GameBackend s_backend;

// Pages of the active mod first, then the set installed beside the executable.
std::string pageDirectory()
{
    const std::string mod = settings->stringGet(std::string("GSModDirectory"), std::string("mods/bf2"));
    const std::string inMod = mod + "/ModernMenu";
    if (GetFileAttributesA((inMod + "/mainmenu.rml").c_str()) != INVALID_FILE_ATTRIBUTES)
        return inMod;
    std::string beside = executableDirectory() + "/ModernMenu";
    for (char& c : beside)
        if (c == '\\')
            c = '/';
    return beside;
}

void* renderDevice()
{
    typedef void* (*GetDevice)();
    HMODULE renderer = GetModuleHandleA("RendDX9.dll");
    GetDevice get = renderer
        ? reinterpret_cast<GetDevice>(GetProcAddress(renderer, "bf2GetRenderDevice")) : 0;
    return get ? get() : 0;
}

// Never deleted: at process exit the device is gone before static destructors run.
modernmenu::Ui* s_ui = 0;
void*           s_uiDevice = 0;

bool draw(modernmenu::Page page)
{
    if (!s_enabled || s_failed)
        return false;
    void* device = renderDevice();
    if (!device)
    {
        s_failed = true;
        logLine("modern menu: the renderer gives no device (old RendDX9.dll?)");
        return false;
    }
    if (!s_ui)
    {
        const std::string pages = pageDirectory();
        logLine("modern menu: pages in " + pages);
        s_ui = modernmenu::Ui::create(s_backend, device, pages);
        s_uiDevice = device;
        if (!s_ui)
        {
            s_failed = true;
            return false;
        }
    }
    else if (s_uiDevice != device)
    {
        s_failed = true;
        logLine("modern menu: the device was replaced; restart the game to use the modern menu again");
        return false;
    }
    return s_ui->draw(page, device);
}

} // namespace

int& enabledSetting() { return s_enabled; }

void onMainMenuInit()
{
    if (s_initDone)
        return;
    s_initDone = true;
    if (mainConsoleObjects)
        mainConsoleObjects->registerConsoleObjects(consoleBindingList("openbf2.modernmenu.console"));
    // The player's client settings (META settings registry). Only the first menu runs it, so a
    // value typed in the console afterwards stays.
    const std::string settingsFile("settings/openbf2-clientsettings.con");
    if (io::fileManager->fileExists(settingsFile))
        io::mainConsole->run(settingsFile, std::string(""), std::string(""), std::string(""),
                             std::string(""), std::string(""), std::string(""), std::string(""),
                             std::string(""), io::Console::ignoredString_);
}

bool mainMenuActive()
{
    // The login screens are still in the swf, and joining or hosting needs a profile.
    return s_enabled && !s_failed && currentProfile() != 0;
}

bool drawMainMenu()
{
    return mainMenuActive() && draw(modernmenu::Page::MainMenu);
}

bool drawLoading()
{
    if (!s_enabled || s_failed || s_backend.loadingProgress() >= 0.999f)
        return false;                          // the swf shows the Join button and the round result
    return draw(modernmenu::Page::Loading);
}

void mouseMove(int x, int y)
{
    if (s_ui)
        s_ui->mouseMove(x, y);
}

void mouseButton(bool down)
{
    if (s_ui)
        s_ui->mouseButton(down);
}

void character(char c)
{
    if (s_ui && c)
        s_ui->character(static_cast<unsigned char>(c), (GetKeyState(VK_CONTROL) & 0x8000) != 0,
                        (GetKeyState(VK_SHIFT) & 0x8000) != 0);
}

} } } // namespace dice::hfe::modern

// Console: openbf2.menu.modern 0|1. A dotted property name on the object "openbf2", because the
// console splits a command at the first dot.
namespace dice { namespace hfe {

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("menu.modern", int, true, modern::enabledSetting(),
                              ([](int value) { modern::enabledSetting() = value; }),
                              "openbf2.modernmenu.console")

} }

#endif
