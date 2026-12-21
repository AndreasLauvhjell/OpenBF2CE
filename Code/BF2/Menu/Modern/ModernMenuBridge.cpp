// [CHOSEN, not recovered] Modern menu: the engine side. Connects the retail menu logic classes,
// ISwiffHost and the console with the RmlUi pages (ModernMenuUi.h).
#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(BF2_MODERN_MENU)

#include "ModernMenuBridge.h"
#include "ModernMenuUi.h"
#include "ModernMenuData.h"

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

namespace modern
{
int& leaderboardScrollSetting();
int& zipOnlySetting();
float& creditsPhotoSecondsSetting();
int& enabledSetting();
float& openDelaySetting();
float& closeDelaySetting();
}

namespace modern {
namespace {

int  s_enabled = 0;            // openbf2.menu.modern
int  s_leaderboardScroll = 1;  // openbf2.menu.leaderboardScroll
float s_creditsPhotoSeconds = 0.8f;    // openbf2.menu.creditsPhotoSeconds
int  s_zipOnly = 0;            // openbf2.menu.zipOnly
// Menu timing. [CHOSEN, not recovered] Retail waits 2 s before it builds the menu and closes it with
// Escape only after more than 3 s.
float s_openDelay = 0.0f;      // openbf2.menu.openDelay, seconds
float s_closeDelay = 0.5f;     // openbf2.menu.closeDelay, seconds; stops key repeat from closing
DWORD s_keyTick = 0;           // the menu key; 0 when the menu was not opened by it
DWORD s_initTick = 0;          // MainMenuLogic::init
bool  s_timingPending = false;
DWORD s_movieMs = 0;           // MainMenuLogic::init up to the loaded Flash movie
DWORD s_createMs = 0;          // the first time: RmlUi, fonts, pages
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

std::string environment(const char* name)
{
    char value[MAX_PATH] = {};
    const DWORD length = GetEnvironmentVariableA(name, value, MAX_PATH);
    return length > 0 && length < MAX_PATH ? std::string(value, length) : std::string();
}

// One log file, started again on every run: OPENBF2_MODERN_MENU_LOG, else beside the executable.
void logLine(const std::string& line)
{
    static bool started = false;
    static const std::string path = environment("OPENBF2_MODERN_MENU_LOG").empty()
        ? executableDirectory() + "\\modernmenu.log" : environment("OPENBF2_MODERN_MENU_LOG");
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

// RendDX9.dll owns the device and the Bink player; see RendDX9/ModernMenuDevice.cpp.
template <class Function>
Function rendererExport(const char* name)
{
    HMODULE renderer = GetModuleHandleA("RendDX9.dll");
    return renderer ? reinterpret_cast<Function>(GetProcAddress(renderer, name)) : 0;
}

// The retail menu movie of the mod, else of base BF2; silent. Held while the main menu exists, so
// that its texture is gone before a level loads or the game exits.
void* s_movie = 0;
bool  s_movieTried = false;

void closeMenuMovie()
{
    typedef void (*Close)(void*);
    const Close close = rendererExport<Close>("bf2ModernVideoClose");
    if (s_movie && close)
        close(s_movie);
    s_movie = 0;
    s_movieTried = false;
}

void* menuMovie()
{
    if (s_movieTried)
        return s_movie;
    s_movieTried = true;
    typedef void* (*Open)(const char*);
    const Open open = rendererExport<Open>("bf2ModernVideoOpen");
    if (!open)
        return 0;
    const std::string mod = settings->stringGet(std::string("GSModDirectory"), std::string("mods/bf2"));
    s_movie = open((mod + "/Movies/menu_loggedin.bik").c_str());
    if (!s_movie)
        s_movie = open("mods/bf2/Movies/menu_loggedin.bik");
    if (!s_movie)
        logLine("modern menu: no menu movie");
    return s_movie;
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
    void joinServer(const std::string& address, int port, const std::string& password) override
    {
        if (ui::ISwiffHost* host = swiffHost())
        {
            host->setJoinPassword(password);
            host->setFlagEC4(false);                   // a resize leaves it set; join would refuse
            if (!host->joinServer(address, port, 29900))
                logLine("join refused: " + address);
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
    std::string version() override
    {
        std::string text;
        if (ui::ISwiffHost* host = swiffHost())
            host->getVersionString(text);
        return text;
    }
    std::string namePrefix() override { return data::namePrefix(); }
    void setNamePrefix(const std::string& prefix) override { data::setNamePrefix(prefix); }
    std::vector<modernmenu::Army> armies() override { return data::armies(); }
    std::string startBattle(const std::string& map, float skill) override { return data::startBattle(map, skill); }
    void resetSettings(const std::string& group) override { data::resetSettings(group); }
    std::vector<modernmenu::MapChoice> maps(const std::string& mode, bool bots) override
    {
        return data::maps(mode, bots);
    }
    modernmenu::GameSetup gameSetupDefaults() override { return data::gameSetupDefaults(); }
    std::string createGame(const modernmenu::GameSetup& setup) override { return data::createGame(setup); }
    std::string instantBattle() override { return data::instantBattle(); }
    bool deleteProfile(int index) override { return data::deleteProfile(index); }
    void clearHistory() override { data::clearHistory(); }
    bool autoReady() override { return data::autoReady(); }
    modernmenu::LoadingInfo loadingInfo() override { return data::loadingInfo(); }
    bool popMessage(std::string& out) override
    {
        if (data::disconnectReason(out))
            return true;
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
    modernmenu::RoundResult roundResult() override
    {
        modernmenu::RoundResult result;
        ui::ISwiffHost* host = swiffHost();
        const SwiffEndOfRoundInfo* info = host ? host->getEndOfRoundInfo() : 0;
        if (!info)
            return result;
        result.mapName = info->mapName;
        result.winner = info->winner;
        result.mode = info->gameMode;
        for (const SwiffEndOfRoundTopPlayer& player : info->topPlayers)
        {
            if (player.name.empty())
                continue;
            modernmenu::RoundTopPlayer row;
            row.name = player.name;
            row.combat = player.skillScore;
            row.teamwork = player.teamScore;
            row.command = player.cmdScore;
            result.topPlayers.push_back(row);
        }
        for (int i = 0; i < 7; ++i)
        {
            result.kitLeaders[i].name = info->kitLeaders[i].name;
            result.kitLeaders[i].score = info->kitLeaders[i].score;
            result.vehicleLeaders[i].name = info->vehicleLeaders[i].name;
            result.vehicleLeaders[i].score = info->vehicleLeaders[i].score;
        }
        for (int t = 0; t < 2; ++t)
        {
            result.teams[t].name = info->teams[t].name;
            for (const SwiffEndOfRoundPlayer& player : info->teams[t].players)
            {
                modernmenu::RoundPlayer row;
                row.name = player.name;
                row.score = player.score;
                row.kills = player.kills;
                row.deaths = player.deaths;
                row.teamScore = player.teamScore;
                row.commander = player.isCommander;
                row.local = player.isLocalPlayer;
                result.teams[t].players.push_back(row);
            }
        }
        return result;
    }
    bool canJoinGame() override
    {
        ui::ISwiffHost* host = swiffHost();
        return host && !host->getFlag7B8() && !host->getFlagEA8();   // what getIsLoading reads
    }
    void joinGame() override
    {
        if (ui::ISwiffHost* host = swiffHost())
        {
            MenuEvent event;
            event.type = 15;                           // what dice.bf2.Logic.readyToPlay queues
            host->pushEvent(event);
        }
    }
    void beginSettings(const std::string& group) override { data::beginSettings(group); }
    bool loadSetting(const std::string& key, modernmenu::Setting& out) override { return data::loadSetting(key, out); }
    void storeSetting(const std::string& key, const std::string& value) override { data::storeSetting(key, value); }
    std::string applySettings(const std::string& group) override
    {
        if (group == "video")
            closeMenuMovie();                          // a device reset must not find its texture
        return data::applySettings(group);
    }
    void videoPreset(int scheme) override { data::videoPreset(scheme); }
    std::vector<modernmenu::BindingRow> bindingRows() override { return data::bindingRows(); }
    std::string captureBinding(const std::string& map, int input, bool negative, bool alternate) override
    {
        return data::captureBinding(map, input, negative, alternate);
    }
    void resetControls() override { data::resetControls(); }
    std::string loginOnline(const std::string& id, const std::string& password, bool remember) override
    {
        closeMenuMovie();                              // the login applies the profile's video mode
        return data::loginOnline(id, password, remember);
    }
    std::string createOnlineAccount(const std::string& nick, const std::string& email,
                                    const std::string& password, const std::string& country,
                                    bool remember) override
    {
        closeMenuMovie();
        return data::createOnlineAccount(nick, email, password, country, remember);
    }
    std::vector<modernmenu::ListItem> demos() override { return data::demos(); }
    void playDemo(int id) override { data::playDemo(id); }
    void deleteDemo(int id) override { data::deleteDemo(id); }
    std::vector<modernmenu::ListItem> bookmarks() override { return data::bookmarks(); }
    std::string downloadBookmark(int id) override { return data::downloadBookmark(id); }
    void removeBookmark(int id) override { data::removeBookmark(id); }
    std::string downloadStatus() override { return data::downloadStatus(); }
    void cancelDownload() override { data::cancelDownload(); }
    std::vector<modernmenu::Choice> countries() override { return data::countries(); }
    bool micTest(bool on) override { return data::micTest(on); }
    float micLevel() override { return data::micLevel(); }
    std::vector<modernmenu::ListItem> mods() override { return data::mods(); }
    void activateMod(int id) override { data::activateMod(id); }
    void modHomepage(int id) override { data::modHomepage(id); }
    bool searchPlayers(const std::string& name, std::vector<modernmenu::ListItem>& out, std::string& reason) override
    {
        return data::searchPlayers(name, out, reason);
    }
    bool unlocks(int pid, std::vector<modernmenu::ListItem>& out, int& available, std::string& reason) override
    {
        return data::unlocks(pid, out, available, reason);
    }
    std::string unlock(int id) override { return data::unlock(id); }
    bool awards(int pid, modernmenu::AwardSet& out, std::string& reason) override
    {
        return data::awards(pid, out, reason);
    }
    void browse(const std::string& source) override { data::browse(source); }
    void setFavourite(const modernmenu::ServerRow& server, bool favourite) override
    {
        data::setFavourite(server, favourite);
    }
    bool serverDetails(const modernmenu::ServerRow& server, std::vector<modernmenu::StatLine>& lines,
                       std::vector<std::vector<std::string>>& players, std::string& mapImage) override
    {
        return data::serverDetails(server, lines, players, mapImage);
    }
    std::vector<modernmenu::BoardCategory> leaderboardCategories() override { return data::leaderboardCategories(); }
    bool leaderboard(int category, int board, int position, modernmenu::BoardPage& out, std::string& reason) override
    {
        return data::leaderboard(category, board, position, out, reason);
    }
    bool leaderboardPlace(int category, int board, int pid, modernmenu::BoardRow& out) override
    {
        return data::leaderboardPlace(category, board, pid, out);
    }
    bool leaderboardScroll() override { return s_leaderboardScroll != 0; }
    float creditsPhotoSeconds() override { return s_creditsPhotoSeconds > 0.1f ? s_creditsPhotoSeconds : 0.1f; }
    std::string gameText(const std::string& key, const std::string& fallback) override
    {
        return data::localised(key, fallback);
    }
    bool readGameFile(const std::string& path, std::string& data) override
    {
        return data::readGameFile(path, data);
    }
    bool browsing() override { return data::browsing(); }
    bool serversPending() override { return data::serversPending(); }
    bool serverList(std::vector<modernmenu::ServerRow>& out, long long& revision) override
    {
        return data::serverList(out, revision);
    }
    void joinListed(const modernmenu::ServerRow& server, const std::string& password) override
    {
        data::joinListed(server, password);
    }
    bool loggedIn() override { return currentProfile() != 0; }
    std::vector<modernmenu::ProfileRow> profiles() override { return data::profiles(); }
    bool login(int index, const std::string& password, bool remember) override
    {
        closeMenuMovie();                              // the login applies the profile's video mode
        return data::login(index, password, remember);
    }
    bool createProfile(const std::string& name) override
    {
        closeMenuMovie();
        return data::createProfile(name);
    }
    void logOut() override { data::logOut(); }
    bool playerStats(int pid, modernmenu::StatTable& out, std::string& reason) override
    {
        return data::playerStats(pid, out, reason);
    }
    void playSound(const std::string& name) override
    {
        if (ui::ISwiffHost* host = swiffHost())
            host->playSound(name);
    }
    bool gameVideoFrame(modernmenu::VideoFrame& out) override
    {
        typedef void* (*Frame)(void*, int*, int*, float*, float*);
        const Frame frame = rendererExport<Frame>("bf2ModernVideoFrame");
        void* movie = frame ? menuMovie() : 0;
        if (!movie)
            return false;
        out.texture = frame(movie, &out.width, &out.height, &out.u, &out.v);
        return out.texture != 0;
    }
    void log(const std::string& line) override { logLine(line); }
};

GameBackend s_backend;

// Page folders, first wins: the active mod's ModernMenu folder, then the one beside the executable.
// What they lack comes from a mounted zip (ModernMenu/ in the game's file system). With
// openbf2.menu.zipOnly 1 no folder counts.
std::vector<std::string> pageDirectories()
{
    std::vector<std::string> dirs;
    if (s_zipOnly)
        return dirs;
    const std::string mod = settings->stringGet(std::string("GSModDirectory"), std::string("mods/bf2"));
    std::string beside = executableDirectory() + "/ModernMenu";
    for (char& c : beside)
        if (c == '\\')
            c = '/';
    for (const std::string& dir : { mod + "/ModernMenu", beside })
        if (GetFileAttributesA(dir.c_str()) != INVALID_FILE_ATTRIBUTES)
            dirs.push_back(dir);
    return dirs;
}

void* renderDevice()
{
    typedef void* (*GetDevice)();
    const GetDevice get = rendererExport<GetDevice>("bf2GetRenderDevice");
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
        const std::vector<std::string> pages = pageDirectories();
        for (const std::string& dir : pages)
            logLine("modern menu: page folder " + dir);
        logLine(s_zipOnly ? "modern menu: zipOnly, pages only from ModernMenu/ in the game's zips"
                          : "modern menu: folders first, then ModernMenu/ in the game's zips");
        const DWORD before = GetTickCount();
        s_ui = modernmenu::Ui::create(s_backend, device, pages);
        s_createMs = GetTickCount() - before;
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

// The between-rounds menu serves level loading and the end of a round.
bool s_endOfRound = false;
bool s_roundsDrawn = false;    // the modern page has the screen and the mouse

} // namespace

int& enabledSetting() { return s_enabled; }
int& leaderboardScrollSetting() { return s_leaderboardScroll; }
int& zipOnlySetting() { return s_zipOnly; }
float& creditsPhotoSecondsSetting() { return s_creditsPhotoSeconds; }
float& openDelaySetting() { return s_openDelay; }
float& closeDelaySetting() { return s_closeDelay; }

float menuOpenDelay(float retail)
{
    (void)retail;
    s_keyTick = GetTickCount();
    if (!s_keyTick)
        s_keyTick = 1;
    return s_openDelay > 0.0f ? s_openDelay : 0.0f;
}

bool menuCloseAllowed(bool)
{
    return GetTickCount() - s_initTick >= static_cast<DWORD>(s_closeDelay * 1000.0f);
}

void menuFrameShown()
{
    if (!s_timingPending)
        return;
    s_timingPending = false;
    static bool started = false;
    std::string path = environment("OPENBF2_MODERN_MENU_LOG");
    const size_t slash = path.find_last_of("\\/");
    path = (path.empty() || slash == std::string::npos ? executableDirectory() : path.substr(0, slash))
        + "\\menutiming.log";
    if (FILE* file = std::fopen(path.c_str(), started ? "a" : "w"))
    {
        const DWORD now = GetTickCount();
        std::fprintf(file, "menu open: key to init %ld ms, init to first frame %lu ms "
                           "(of which Flash movie %lu ms, modern menu setup %lu ms), modern %d\n",
                     s_keyTick ? static_cast<long>(s_initTick - s_keyTick) : -1L,
                     static_cast<unsigned long>(now - s_initTick), static_cast<unsigned long>(s_movieMs),
                     static_cast<unsigned long>(s_createMs), mainMenuActive() ? 1 : 0);
        s_createMs = 0;
        std::fclose(file);
        started = true;
    }
    s_keyTick = 0;
}

void menuMovieLoaded()
{
    s_movieMs = GetTickCount() - s_initTick;
}

void onMainMenuInit()
{
    s_initTick = GetTickCount();
    s_timingPending = true;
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
    // A start script can turn the menu on without editing a settings file.
    const std::string forced = environment("OPENBF2_MODERN_MENU");
    if (!forced.empty())
        s_enabled = forced == "1";
}

void onMainMenuClose()
{
    data::micTest(false);                       // the test mutes the game sounds
    closeMenuMovie();
}

void menuUpdate()
{
    if (s_enabled && !s_failed)
        data::runLaunchRequest();
}

bool mainMenuActive()
{
    return s_enabled && !s_failed;
}

bool drawMainMenu()
{
    return mainMenuActive() && draw(modernmenu::Page::MainMenu);
}

void onBetweenRoundsInit()
{
    // A level load raises the flag before it opens this menu; the end of a round does not, and it
    // has filled in the team names.
    ui::ISwiffHost* host = swiffHost();
    const SwiffEndOfRoundInfo* info = host ? host->getEndOfRoundInfo() : 0;
    s_endOfRound = info && !host->getFlag7B8() && !info->teams[0].name.empty();
    s_roundsDrawn = false;
}

bool drawBetweenRounds()
{
    s_roundsDrawn = false;
    if (!s_enabled || s_failed)
        return false;
    if (s_endOfRound && swiffHost() && swiffHost()->getFlag7B8())
        s_endOfRound = false;                  // the next level started loading
    if (s_endOfRound)
        s_roundsDrawn = draw(modernmenu::Page::EndOfRound);
    else
        s_roundsDrawn = draw(modernmenu::Page::Loading);
    return s_roundsDrawn;
}

bool betweenRoundsHasMouse() { return s_roundsDrawn; }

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
BF2_CONSOLE_PROPERTY_FN_NAMED("menu.leaderboardScroll", int, true, modern::leaderboardScrollSetting(),
                              ([](int value) { modern::leaderboardScrollSetting() = value; }),
                              "openbf2.modernmenu.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("menu.zipOnly", int, true, modern::zipOnlySetting(),
                              ([](int value) { modern::zipOnlySetting() = value; }),
                              "openbf2.modernmenu.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("menu.creditsPhotoSeconds", float, true, modern::creditsPhotoSecondsSetting(),
                              ([](float value) { modern::creditsPhotoSecondsSetting() = value; }),
                              "openbf2.modernmenu.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("menu.openDelay", float, true, modern::openDelaySetting(),
                              ([](float value) { modern::openDelaySetting() = value; }),
                              "openbf2.modernmenu.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("menu.closeDelay", float, true, modern::closeDelaySetting(),
                              ([](float value) { modern::closeDelaySetting() = value; }),
                              "openbf2.modernmenu.console")

} }

#endif
