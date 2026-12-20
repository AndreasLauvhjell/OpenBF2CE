// [CHOSEN, not recovered] Modern menu: games on this computer, the command line's join/host request,
// disconnect reasons and the loading screen's texts. Does what the Flash pages do through the same
// engine interfaces (META/notes/menu/parity-audit.md).
#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(BF2_MODERN_MENU)

#include "ModernMenuData.h"

#include "../ISwiffHost.h"
#include "../../Game/IModInfo.h"
#include "../../Core/ClassManager.h"
#include "../../Core/SmartItf.h"               // classManager
#include "../../Game/AudioSettings.h"
#include "../../Game/GeneralSettings.h"
#include "../../Game/GameServerSettings.h"
#include "../../Game/LocalProfileManager.h"
#include "../../Game/GlobalSettings.h"
#include "../IMenuTeamManager.h"
#include "../MenuTeamManagerData.h"
#include "../../Game/Main/BF2ClientSeams.h"    // g_audioSettings, g_generalSettings

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cctype>

namespace dice { namespace hfe { namespace modern { namespace data {
namespace {

ui::ISwiffHost* host()
{
    return static_cast<ui::ISwiffHost*>(classManager->getSingleton(std::string("SwiffHost")));
}

IGeneralSettings* general() { return static_cast<IGeneralSettings*>(g_generalSettings); }

IGameServerSettings* server()
{
    return static_cast<IGameServerSettings*>(classManager->getSingleton(std::string("GameServerSettings")));
}

const IModInfo::Mod* currentMod()
{
    IBase* info = classManager->getSingleton(std::string("ModInfo"));
    return info ? static_cast<IModInfo*>(info)->getCurrentMod() : 0;
}

std::string lower(std::string value)
{
    for (char& c : value)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

// The game's own text for a key, or fallback when there is none.
std::string localized(const std::string& key, const std::string& fallback)
{
    ui::ISwiffHost* h = host();
    std::wstring wide;
    if (!h || key.empty() || !h->getLocalizedString(wide, key) || wide.empty())
        return fallback;
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), 0, 0, 0, 0);
    std::string result(static_cast<size_t>(size), '\0');
    if (size)
        WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), &result[0], size, 0, 0);
    return result == key ? fallback : result;
}

// The bot layout of a map size, as dice.bf2.Multiplay.addMapToMapList picks it.
std::string botLayer(const std::string& mode, int size)
{
    if (mode == "gpm_coop")
        return mode;
    return size <= 16 ? "sp1" : size <= 32 ? "sp2" : "sp3";
}

// dice.bf2.Multiplay.createServer.
std::string hostGame()
{
    ui::ISwiffHost* h = host();
    bool running = false;
    h->isGameRunning(&running);
    if (running)
        return "Disconnect from the current game first.";
    if (!h->checkDisc())
    {
        h->reportNoDisc();
        return "The game disc was not found.";
    }
    if (server()->getRoundsPerMap() == 0)
        return "Number of rounds must be greater than 0.";
    std::string address;
    int queryPort = 0, port = 0;
    if (!h->getServerSettingsInfo(address, &queryPort, &port))
        return "The server settings are not available.";
    h->setSelectedServer("127.0.0.1", queryPort, port);
    h->setFlagEC4(false);                      // a resize leaves it set; hosting would refuse
    return h->hostServer() ? std::string() : "The game could not be started.";
}

// What the Flash pages set for a game against bots (setSingleplayerSettings).
void trainingSettings()
{
    general()->setUseBots(true);
    general()->setMaxBots(16);
    general()->setMaxBotsIncludeHumans(true);
    if (IAudioSettings* audio = static_cast<IAudioSettings*>(g_audioSettings))
        audio->setVoipEnabled(false);
    IGameServerSettings* s = server();
    s->setMaxPlayers(16);
    s->setTicketRatio(200);
    s->setSpawnTime(15.0f);
    s->setTimeLimit(0);
    s->setScoreLimit(0);
}

} // namespace

std::vector<modernmenu::MapChoice> maps(const std::string& mode, bool bots)
{
    std::vector<modernmenu::MapChoice> result;
    const IModInfo::Mod* mod = currentMod();
    if (!mod)
        return result;
    for (const IModInfo::Map& map : mod->maps)
        for (const IModInfo::GameMode& game : map.gameModes)
        {
            if (lower(game.name) != lower(mode))
                continue;
            for (const IModInfo::MapType& type : game.mapTypes)
            {
                if (bots && !type.ai)
                    continue;
                modernmenu::MapChoice choice;
                choice.path = map.path;
                choice.name = map.name;
                choice.size = type.players;
                choice.description = localized(map.briefingLocId, map.briefing);
                const std::string info = "game:Levels/" + map.path + "/Info/";
                choice.image = info + (lower(mode) == "gpm_cq" && type.players == 16 ? std::string("sp1_16")
                    : lower(mode) + "_" + std::to_string(type.players)) + "_menuMap.png";
                result.push_back(choice);
            }
        }
    return result;
}

modernmenu::GameSetup gameSetupDefaults()
{
    modernmenu::GameSetup setup;
    IGameServerSettings* s = server();
    if (!s || !general())
        return setup;
    setup.serverName = s->getServerName();
    setup.password = s->getPassword();
    setup.maxPlayers = s->getMaxPlayers();
    setup.roundsPerMap = s->getRoundsPerMap();
    setup.timeLimit = s->getTimeLimit() / 60;
    setup.ticketRatio = s->getTicketRatio();
    setup.spawnTime = static_cast<int>(s->getSpawnTime());
    setup.friendlyFire = s->getSoldierFF() != 0;
    setup.botCount = general()->getMaxBots();
    setup.botSkill = general()->getBotSkill();
    setup.reviveTime = static_cast<int>(s->getManDownTime());
    return setup;
}

std::string createGame(const modernmenu::GameSetup& setup)
{
    ui::ISwiffHost* h = host();
    if (!h || !server() || !general())
        return "The game is not ready.";
    if (setup.map.empty())
        return "Choose a map.";
    bool running = false;
    h->isGameRunning(&running);
    if (running)
        return "Disconnect from the current game first.";

    h->setGameMode(setup.mode);
    if (setup.bots)
    {
        trainingSettings();
        general()->setBotSkill(setup.botSkill);
        general()->setMaxBots(setup.botCount);
        general()->setMaxBotsIncludeHumans(setup.mode != "gpm_coop");
    }
    else
    {
        general()->setUseBots(false);
        general()->setMaxBotsIncludeHumans(false);
    }
    IGameServerSettings* s = server();
    s->setInternet(false);
    if (!setup.serverName.empty())
        s->setServerName(setup.serverName);
    s->setPassword(setup.password);
    s->setMaxPlayers(setup.maxPlayers);
    s->setRoundsPerMap(setup.roundsPerMap);
    s->setTimeLimit(setup.timeLimit * 60);
    s->setTicketRatio(setup.ticketRatio);
    s->setSpawnTime(static_cast<float>(setup.spawnTime));
    s->setManDownTime(static_cast<float>(setup.reviveTime));
    const int friendlyFire = setup.friendlyFire ? 100 : 0;
    s->setSoldierFF(friendlyFire);
    s->setVehicleFF(friendlyFire);
    s->setSoldierSplashFF(friendlyFire);
    s->setVehicleSplashFF(friendlyFire);
    s->setAutoBalanceTeam(setup.autoBalance);
    s->setNoVehicles(setup.infantryOnly);
    // Against bots the Flash page sets the team ratio from the difficulty (115 on Hard).
    s->setTeamRatio(static_cast<float>(setup.bots ? (setup.botSkill >= 1.0f ? 115 : 100) : setup.teamRatio));
    if (setup.mode == "gpm_coop")
        s->setCoopBotCount(setup.botCount);
    s->apply();

    h->clearServerEntries();
    std::vector<modernmenu::RotationEntry> rotation = setup.rotation;
    if (rotation.empty())
    {
        modernmenu::RotationEntry only;
        only.path = setup.map;
        only.mode = setup.mode;
        only.size = setup.mapSize;
        rotation.push_back(only);
    }
    for (const modernmenu::RotationEntry& entry : rotation)
        h->addServerEntry(entry.path, setup.bots ? botLayer(entry.mode, entry.size) : entry.mode, entry.size);
    return hostGame();
}

namespace {

// A game against bots on one map, as the Flash pages start it.
std::string battle(const std::string& level, float skill)
{
    ui::ISwiffHost* h = host();
    h->setGameMode("gpm_cq");
    trainingSettings();
    if (skill >= 0.0f)
        general()->setBotSkill(skill);
    server()->setRoundsPerMap(99);
    server()->apply();
    h->clearServerEntries();
    h->addServerEntry(level, botLayer("gpm_cq", 16), 16);
    return hostGame();
}

} // namespace

std::string startBattle(const std::string& map, float skill)
{
    ui::ISwiffHost* h = host();
    if (!h || !server() || !general())
        return "The game is not ready.";
    if (map.empty())
        return "Choose a map.";
    bool running = false;
    h->isGameRunning(&running);
    if (running)
        return "Disconnect from the current game first.";
    return battle(map, skill);
}

std::string namePrefix()
{
    IBase* settings = classManager->getSingleton(std::string("GlobalSettings"));
    return settings ? static_cast<IGlobalSettings*>(settings)->getNamePrefix() : std::string();
}

void setNamePrefix(const std::string& prefix)
{
    IBase* settings = classManager->getSingleton(std::string("GlobalSettings"));
    if (settings)
        static_cast<IGlobalSettings*>(settings)->setNamePrefix(prefix);
}

std::vector<modernmenu::Army> armies()
{
    std::vector<modernmenu::Army> result;
    ui::ISwiffHost* h = host();
    IMenuTeamManager* teams = h ? static_cast<IMenuTeamManager*>(h->getMenuTeamManager()) : 0;
    if (!teams)
        return result;
    for (int t = 0; t < teams->getTeamCount(); ++t)
    {
        const MenuTeam* team = teams->getTeam(static_cast<unsigned int>(t));
        if (!team)
            continue;
        modernmenu::Army army;
        army.id = team->teamId;
        army.name = localized(team->name, team->name);
        static const char* const names[7] = { "Anti-tank", "Assault", "Engineer", "Medic", "Spec Ops", "Support", "Sniper" };
        for (size_t k = 0; k < team->kits.size() && k < 7; ++k)
        {
            modernmenu::Kit kit;
            kit.name = names[k];
            kit.description = localized("1_1_KITDESC_" + std::to_string(k), std::string());
            for (const MenuEquipment& equipment : team->kits[k].equipment)
            {
                modernmenu::KitItem item;
                item.id = equipment.templateName;
                item.name = localized(equipment.displayName, equipment.templateName);
                item.description = localized(equipment.description, std::string());
                item.image = "game:Objects/Weapons/handheld/" + item.id + "/info/weaponIcon.png";
                item.damage = equipment.stat70;
                item.accuracy = equipment.stat74;
                item.rateOfFire = equipment.stat78;
                item.unlock = equipment.unlockLevel > 0;
                kit.items.push_back(item);
            }
            army.kits.push_back(kit);
        }
        result.push_back(army);
    }
    return result;
}

std::string instantBattle()
{
    ui::ISwiffHost* h = host();
    if (!h || !server() || !general())
        return "The game is not ready.";
    bool running = false;
    h->isGameRunning(&running);
    if (running)
        return "Disconnect from the current game first.";
    std::string level;
    if (!h->getSpStartupMap(level) || level.empty())
        return "This mod has no startup map.";
    return battle(level, -1.0f);
}

bool deleteProfile(int index)
{
    IBase* manager = classManager->getSingleton(std::string("LocalProfileManager"));
    return manager && static_cast<ILocalProfileManager*>(manager)->deleteProfile(index);
}

void clearHistory()
{
    if (general())
    {
        general()->clearServerHistory();
        IBase* manager = classManager->getSingleton(std::string("LocalProfileManager"));
        if (manager && static_cast<ILocalProfileManager*>(manager)->getCurrentProfile())
            static_cast<ILocalProfileManager*>(manager)->saveCurrentProfile();
    }
}

bool autoReady()
{
    return general() && general()->getAutoReady();
}

modernmenu::LoadingInfo loadingInfo()
{
    modernmenu::LoadingInfo info;
    ui::ISwiffHost* h = host();
    if (!h)
        return info;
    const std::string current = h->getCurrentMapName();
    if (current.empty() || current[0] == '$')
        return info;
    info.map = current;
    info.mode = h->getCurrentMapGameMode();
    if (const std::string* welcome = h->getServerNameString())
        info.welcome = *welcome;
    const int size = h->getCurrentMapSize();
    std::string wanted = lower(current);
    std::replace(wanted.begin(), wanted.end(), ' ', '_');
    if (const IModInfo::Mod* mod = currentMod())
        for (const IModInfo::Map& map : mod->maps)
        {
            std::string path = lower(map.path);
            std::replace(path.begin(), path.end(), ' ', '_');
            if (path != wanted && lower(map.name) != lower(current))
                continue;
            info.map = map.name;
            info.description = localized(map.briefingLocId, map.briefing);
            info.image = "game:Levels/" + map.path + "/Info/loadmap.png";
            if (size > 0 && !info.mode.empty())
                info.mode += " - " + std::to_string(size);
            break;
        }
    return info;
}

bool disconnectReason(std::string& out)
{
    ui::ISwiffHost* h = host();
    const int id = h ? h->getMessageId() : 0;
    if (id == 0)
        return false;
    h->setMessageId(0);                        // told once, as dice.bf2.Logic.getActivateReason does
    // The ids and texts of the Flash menu's startup script; the game has a LOCERROR_ text for most.
    struct Reason { int id; const char* key; const char* text; };
    static const Reason kReasons[] = {
        { 1, "kicked", "You were kicked from the server." },
        { 2, "banned", "You are banned from the server." },
        { 3, "connection", "The connection was lost." },
        { 4, "cdkey", "The CD key was refused." },
        { 5, "cdkeynotvalid", "The CD key is not valid." },
        { 6, "modifiedcontent", "Your game files differ from the server's." },
        { 7, "invalidexe", "The server does not accept this game executable." },
        { 8, "olderversion", "The server runs an older version." },
        { 9, "newerversion", "The server runs a newer version." },
        { 10, "serverreset", "The server was restarted." },
        { 11, "invalidsrvpassword", "Wrong server password." },
        { 12, "invalidsrvpassword", "Wrong server password." },
        { 13, "serverfull", "The server is full." },
        { 14, "srvpunkbuster", "The server requires PunkBuster." },
        { 15, "connectionfailed", "The connection to the server failed." },
        { 21, "mapmissing", "You do not have the server's map." },
        { 22, "punkbuster", "PunkBuster removed you from the server." },
        { 23, "dataacritical", "The game data could not be checked." },
        { 24, "reservedslots", "The free slots are reserved." },
        { 25, "keydisabled", "The CD key is disabled." },
        { 26, "xpack1notinstalled", "Special Forces is not installed." },
        { 27, "xpack1cdkey", "Armored Fury is not installed." },
        { 28, "mapNotAuthorized", "You are not allowed to play this map." },
        { 29, "mapNotAuthorizedBP2", "You are not allowed to play this map." },
        { 30, "modnotfound", "You do not have the server's mod." },
    };
    if (id == 20)                              // back to the menu on purpose: the retail menu says nothing
        return false;
    for (const Reason& reason : kReasons)
        if (reason.id == id)
        {
            out = localized(std::string("LOCERROR_") + reason.key, reason.text);
            return true;
        }
    out = "Disconnected (reason " + std::to_string(id) + ").";
    return true;
}

void runLaunchRequest()
{
    ui::ISwiffHost* h = host();
    const int page = h ? h->getPage() : 0;
    if (page == 0)
        return;
    IBase* manager = classManager->getSingleton(std::string("LocalProfileManager"));
    if (!manager || !static_cast<ILocalProfileManager*>(manager)->getCurrentProfile())
        return;                                // after the login, as commandlineActivate does
    bool running = false;
    h->isGameRunning(&running);
    h->setPage(0);                             // once
    if (running)
        return;
    h->setFlagEC4(false);
    if (page == 1)
        h->playNow();                          // posts its own message when no server fits
    else if (page == 2 || page == 3)
    {
        // dice.bf2.Logic.joinCommandlineServer: the +password value when the menu has none.
        if (h->getJoinPassword().empty())
            h->setJoinPassword(h->getPasswordSetting());
        h->joinServer(h->getJoinAddressSetting(), h->getPortSetting(), 0);
    }
    else if (page == 4 || page == 5)
    {
        std::string address;
        int queryPort = 0, port = 0;
        if (h->getServerSettingsInfo(address, &queryPort, &port))
        {
            h->setSelectedServer("127.0.0.1", queryPort, port);
            h->hostServer();
        }
    }
}

} } } } // namespace dice::hfe::modern::data

#endif
