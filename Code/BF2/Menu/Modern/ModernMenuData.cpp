// [CHOSEN, not recovered] Modern menu: see ModernMenuData.h.
#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(BF2_MODERN_MENU)

#include "ModernMenuData.h"

#include "../ISwiffHost.h"
#include "../IServerBrowser.h"
#include "../../Game/IModInfo.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Stream/IStream.h"
#include "../../Core/ClassManager.h"
#include "../../Core/SmartItf.h"               // classManager
#include "../../Game/AudioSettings.h"
#include "../../Game/ControlSettings.h"
#include "../../Game/GeneralSettings.h"
#include "../../Game/VideoSettings.h"
#include "../../Game/LocalProfileManager.h"
#include "../../Game/ProfileManager.h"
#include "../../Game/Main/BF2ClientSeams.h"    // g_audioSettings ... g_videoSettings
#include "../../IO/Input/ControlMapManager.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace dice { namespace hfe { namespace io { extern IBase* controlMapManager; } } }   // Core/Globals.cpp

namespace dice { namespace hfe { namespace modern { namespace data {
namespace {

IVideoSettings*   video()    { return static_cast<IVideoSettings*>(g_videoSettings); }
IAudioSettings*   audio()    { return static_cast<IAudioSettings*>(g_audioSettings); }
IGeneralSettings* general()  { return static_cast<IGeneralSettings*>(g_generalSettings); }
IControlSettings* controls() { return static_cast<IControlSettings*>(g_controlSettings); }

ILocalProfileManager* localProfiles()
{
    return static_cast<ILocalProfileManager*>(classManager->getSingleton(std::string("LocalProfileManager")));
}

ui::ISwiffHost* host()
{
    return static_cast<ui::ISwiffHost*>(classManager->getSingleton(std::string("SwiffHost")));
}

void saveProfile()
{
    ILocalProfileManager* manager = localProfiles();
    if (manager && manager->getCurrentProfile())
        manager->saveCurrentProfile();
}

std::string text(float value)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%g", value);
    return buffer;
}
std::string text(int value)  { return std::to_string(value); }
std::string text(bool value) { return value ? "1" : "0"; }
float asFloat(const std::string& value) { return static_cast<float>(std::atof(value.c_str())); }
int   asInt(const std::string& value)   { return std::atoi(value.c_str()); }
bool  asBool(const std::string& value)  { return value == "1"; }

void addNames(modernmenu::Setting& out, const std::vector<std::string>& names)
{
    for (const std::string& name : names)
        out.choices.push_back({ name, name });
}

// ---- video ----

struct Quality
{
    const char* key;
    int  (IVideoSettings::*get)();
    void (IVideoSettings::*set)(int);
    int  (IVideoSettings::*minimum)();
    int  (IVideoSettings::*maximum)();
};

#define BF2_QUALITY(key, Name) { key, &IVideoSettings::get##Name, &IVideoSettings::set##Name, \
                                 &IVideoSettings::get##Name##Min, &IVideoSettings::get##Name##Max }
const Quality kQualities[] = {
    BF2_QUALITY("video.terrain", TerrainQuality),
    BF2_QUALITY("video.effects", EffectsQuality),
    BF2_QUALITY("video.geometry", GeometryQuality),
    BF2_QUALITY("video.texture", TextureQuality),
    BF2_QUALITY("video.lighting", LightingQuality),
    BF2_QUALITY("video.dynamicShadows", DynamicShadowsQuality),
    BF2_QUALITY("video.dynamicLighting", DynamicLightingQuality),
    BF2_QUALITY("video.textureFiltering", TextureFilteringQuality),
};
#undef BF2_QUALITY

// ---- audio, game, controls: plain value settings ----

struct FloatItem { const char* key; float (*get)(); void (*set)(float); };
struct BoolItem  { const char* key; bool (*get)();  void (*set)(bool);  };

// One channel of the crosshair colour (red, green, blue, alpha).
template <int Channel> float crosshair()
{
    const GeneralSettingsRgba c = general()->getCrosshairColor();
    const int values[4] = { c.red, c.green, c.blue, c.alpha };
    return static_cast<float>(values[Channel]);
}
template <int Channel> void setCrosshair(float value)
{
    const GeneralSettingsRgba c = general()->getCrosshairColor();
    int values[4] = { c.red, c.green, c.blue, c.alpha };
    values[Channel] = static_cast<int>(value + 0.5f);
    general()->setCrosshairColor(values[0], values[1], values[2], values[3]);
}
float connectionType() { return static_cast<float>(general()->getConnectionType()); }
void setConnectionType(float value) { general()->setConnectionType(static_cast<int>(value)); }

#define BF2_ITEM(Type, key, object, Name) { key, [] { return static_cast<Type>(object()->get##Name()); }, \
                                            [](Type v) { object()->set##Name(v); } }
const FloatItem kFloats[] = {
    BF2_ITEM(float, "audio.effectsVolume", audio, EffectsVolume),
    BF2_ITEM(float, "audio.musicVolume", audio, MusicVolume),
    BF2_ITEM(float, "audio.helpVoiceVolume", audio, HelpVoiceVolume),
    BF2_ITEM(float, "audio.voipPlayback", audio, VoipPlaybackVolume),
    BF2_ITEM(float, "audio.voipCapture", audio, VoipCaptureVolume),
    BF2_ITEM(float, "audio.voipThreshold", audio, VoipCaptureThreshold),
    BF2_ITEM(float, "game.hudTransparency", general, HUDTransparency),
    BF2_ITEM(float, "game.minimapTransparency", general, MinimapTransparency),
    BF2_ITEM(float, "game.mapIconTransparency", general, MapIconAlphaTransparency),
    { "game.crosshairRed", crosshair<0>, setCrosshair<0> },
    { "game.crosshairGreen", crosshair<1>, setCrosshair<1> },
    { "game.crosshairBlue", crosshair<2>, setCrosshair<2> },
    { "game.crosshairAlpha", crosshair<3>, setCrosshair<3> },
    { "game.connectionType", connectionType, setConnectionType },
    BF2_ITEM(float, "controls.mouseSensitivity", controls, MouseSensitivity),
    BF2_ITEM(float, "controls.keyboardSensitivity", controls, KeyboardSensitivity),
    BF2_ITEM(float, "controls.yawFactor", controls, YawFactor),
    BF2_ITEM(float, "controls.pitchFactor", controls, PitchFactor),
};
const BoolItem kBools[] = {
    BF2_ITEM(bool, "audio.eax", audio, EnableEAX),
    BF2_ITEM(bool, "audio.englishOnlyVoices", audio, EnglishOnlyVoices),
    BF2_ITEM(bool, "audio.voip", audio, VoipEnabled),
    BF2_ITEM(bool, "audio.voipBoost", audio, VoipBoostEnabled),
    BF2_ITEM(bool, "audio.voipPushToTalk", audio, VoipUsePushToTalk),
    BF2_ITEM(bool, "game.minimapRotate", general, MinimapRotate),
    BF2_ITEM(bool, "game.introMovie", general, ViewIntroMovie),
    BF2_ITEM(bool, "game.confirmQuit", general, ConfirmQuit),
    BF2_ITEM(bool, "game.outOfVoting", general, OutOfVoting),
    BF2_ITEM(bool, "game.autoReady", general, AutoReady),
    BF2_ITEM(bool, "game.autoReload", general, AutoReload),
    BF2_ITEM(bool, "game.reverseItems", general, ItemSelectionReverseItems),
    BF2_ITEM(bool, "controls.invertMouse", controls, InvertMouse),
};
#undef BF2_ITEM

// The control map that the controls page edits.
std::string s_controlMap = "InfantryPlayerInputControlMap";

bool available(const std::string& key)
{
    if (key.compare(0, 6, "video.") == 0)
        return video() != 0;
    if (key.compare(0, 6, "audio.") == 0)
        return audio() != 0;
    if (key.compare(0, 5, "game.") == 0)
        return general() != 0;
    return key.compare(0, 9, "controls.") == 0 && controls() != 0;
}

// ---- server browser ----

std::string s_source = "inet";
std::vector<std::pair<std::string, int>> s_queries;    // saved servers still to be asked
int s_savedRevision = 0;                               // favourites added or removed here

ui::IServerBrowser* browserList()
{
    ui::ISwiffHost* h = host();
    return h ? h->getServerList(s_source) : 0;
}

const char* const kKitNames[7] = { "Anti-tank", "Assault", "Engineer", "Medic", "Spec Ops", "Support", "Sniper" };
const char* const kKitFiles[7] = { "antitank", "assault", "engineer", "medic", "specops", "support", "sniper" };

std::string rankImage(int rank)
{
    return "game:Menu/External/FlashMenu/images/ranks/front/rank_" + std::to_string(rank) + ".png";
}

} // namespace

const std::string& controlMapName() { return s_controlMap; }
void setControlMapName(const std::string& name) { s_controlMap = name; }

EditedControlMap::EditedControlMap() : m_valid(false)
{
    const std::string name = "_" + s_controlMap;
    if (!controls() || !io::controlMapManager
        || !static_cast<io::IControlMapManager*>(io::controlMapManager)->getControlMap(name))
        return;                                // setInvertMouse has no null test of its own
    m_previous = controls()->getActiveControlMapName();
    m_valid = controls()->selectControlMap(name);
}

EditedControlMap::~EditedControlMap()
{
    if (m_valid && !m_previous.empty())
        controls()->selectControlMap(m_previous);
}

void beginSettings(const std::string& group)
{
    if (group == "video" && video())
        video()->revertChanges();
    else if (group == "audio" && audio())
        audio()->revertChanges();
    else if (group == "controls" && controls())
        controls()->backupControlMapsByName(); // the edit copies start from the maps in use
}

bool loadSetting(const std::string& key, modernmenu::Setting& out)
{
    if (key == "controls.map")
    {
        out.value = s_controlMap;
        return false;                          // the page lists the maps; nothing to fill
    }
    if (!available(key))
        return false;
    std::unique_ptr<EditedControlMap> edited;
    if (key.compare(0, 9, "controls.") == 0)
    {
        edited.reset(new EditedControlMap());
        if (!edited->valid())
            return false;
    }
    for (const Quality& quality : kQualities)
        if (key == quality.key)
        {
            const std::vector<std::string> names = video()->getQualityLevelNames();
            for (int level = (video()->*quality.minimum)(); level <= (video()->*quality.maximum)(); ++level)
                out.choices.push_back({ text(level), level >= 0 && level < static_cast<int>(names.size())
                                                         ? names[level] : text(level) });
            out.value = text((video()->*quality.get)());
            return true;
        }
    for (const FloatItem& item : kFloats)
        if (key == item.key)
        {
            out.value = text(item.get());
            return true;
        }
    for (const BoolItem& item : kBools)
        if (key == item.key)
        {
            out.value = text(item.get());
            return true;
        }
    int count = 0;
    if (key == "video.resolution")
    {
        addNames(out, video()->getResolutionList());
        out.value = video()->getResolution();
    }
    else if (key == "video.antialiasing")
    {
        addNames(out, video()->getAntialiasingList());
        out.value = video()->getAntialiasing();
    }
    else if (key == "video.viewDistance")
        out.value = text(video()->getViewDistanceScale());
    else if (key == "audio.provider")
    {
        addNames(out, audio()->getProviderNames(&count));
        out.value = audio()->getProvider();
    }
    else if (key == "audio.soundQuality")
    {
        addNames(out, audio()->getSoundQualityNames(&count));
        out.value = audio()->getSoundQuality();
    }
    else
        return false;
    return true;
}

void storeSetting(const std::string& key, const std::string& value)
{
    if (key == "controls.map")
    {
        s_controlMap = value;
        return;
    }
    if (!available(key))
        return;
    std::unique_ptr<EditedControlMap> edited;
    if (key.compare(0, 9, "controls.") == 0)
    {
        edited.reset(new EditedControlMap());
        if (!edited->valid())
            return;
    }
    for (const Quality& quality : kQualities)
        if (key == quality.key)
        {
            (video()->*quality.set)(asInt(value));
            video()->setCustomVideoOptionScheme();
            return;
        }
    for (const FloatItem& item : kFloats)
        if (key == item.key)
        {
            item.set(asFloat(value));
            return;
        }
    for (const BoolItem& item : kBools)
        if (key == item.key)
        {
            item.set(asBool(value));
            return;
        }
    if (key == "video.resolution")
        video()->setResolution(value);
    else if (key == "video.antialiasing")
        video()->setAntialiasing(value);
    else if (key == "video.viewDistance")
        video()->setViewDistanceScale(asFloat(value));
    else if (key == "audio.provider")
        audio()->setProvider(value);
    else if (key == "audio.soundQuality")
        audio()->setSoundQuality(value);
}

void resetSettings(const std::string& group)
{
    if (group == "video" && video())
        video()->setDefaults();
    else if (group == "audio" && audio())
        audio()->setDefaults();
    else if (group == "controls")
        resetControls();
    else if (group == "game" && general())
    {
        // The values of GeneralSettings::setDefaults for the settings of the page only; that call
        // would also forget the saved servers.
        general()->setCrosshairColor(255, 255, 0, 204);
        general()->setHUDTransparency(204.0f);
        general()->setMinimapTransparency(204.0f);
        general()->setMapIconAlphaTransparency(255.0f);
        general()->setOutOfVoting(false);
        general()->setConfirmQuit(true);
        general()->setItemSelectionReverseItems(false);
        general()->setAutoReload(true);
        general()->setAutoReady(false);
        general()->setMinimapRotate(true);
        general()->setConnectionType(5);
    }
}

std::string applySettings(const std::string& group)
{
    std::string message = "Settings saved.";
    if (group == "video" && video())
    {
        if (!video()->hasChanges())
            return std::string();
        const bool restart = video()->needsRestart();
        if (!video()->apply())
            return "The video settings could not be applied.";
        if (restart)
            message = "Saved. Restart the game to use all video changes.";
    }
    else if (group == "audio" && audio())
    {
        if (!audio()->hasChanges())
            return std::string();
        if (!audio()->apply(true))
            message = "The audio settings could not be applied.";
        else if (localProfiles() && localProfiles()->getCurrentProfile())
            localProfiles()->saveVoiceSettings();
    }
    else if (group == "game" && general())
        general()->apply();
    else if (group == "controls" && controls())
        controls()->restoreControlMaps();      // the edit copies become the maps in use
    else
        return std::string();
    saveProfile();
    return message;
}

void videoPreset(int scheme)
{
    if (!video() || scheme < 0 || scheme > 2)
        return;
    video()->setVideoOptionScheme(scheme);
    video()->applyVideoOptionScheme(0);        // pending values only; Apply takes them into use
}

namespace {

// The saved servers of the favourites or history list.
std::vector<GeneralServerEntry> savedServers(const std::string& source)
{
    std::vector<GeneralServerEntry> result;
    IGeneralSettings* settings = general();
    if (!settings)
        return result;
    if (source == "favourites")
        for (int i = 0; i < settings->getNumFavouriteServers(); ++i)
            result.push_back(*settings->getFavouriteServer(i));
    else if (source == "history")
        for (int i = 0; i < settings->getServerHistoryCount(); ++i)
            result.push_back(*settings->getServerHistory(i));
    return result;
}

void fillRow(const ui::ServerBrowserEntry& entry, modernmenu::ServerRow& row)
{
    row.name = entry.hostName;
    row.map = entry.mapName;
    row.mode = entry.gameMode;
    row.address = entry.address;
    row.players = entry.numPlayers;
    row.maxPlayers = entry.maxPlayers;
    row.ping = entry.ping;
    row.queryPort = entry.queryPort;
    row.hostPort = entry.hostPort;
    row.password = entry.password;
    row.mod = entry.gameVariant;
    row.mapSize = entry.mapSize;
    row.ranked = entry.ranked;
    row.dedicated = entry.dedicated;
    row.punkbuster = entry.antiCheat;
    row.voip = entry.voip;
    row.bots = entry.bots;
    row.pure = entry.pure;
    row.autoRecord = entry.autoRecord;
    if (ui::ISwiffHost* h = host())
    {
        row.sameVersion = entry.gameVersion == "0.0" || entry.gameVersion == h->getVersionStringValue();
        std::string mod = h->getModName();
        const size_t slash = mod.find_last_of("/\\");
        if (slash != std::string::npos)
            mod.erase(0, slash + 1);
        row.sameMod = entry.gameVariant.empty() || _stricmp(entry.gameVariant.c_str(), mod.c_str()) == 0;
    }
}

} // namespace

void setFavourite(const modernmenu::ServerRow& server, bool favourite)
{
    IGeneralSettings* settings = general();
    if (!settings)
        return;
    if (favourite)
        settings->addFavouriteServer(server.address, server.queryPort, server.name);
    else
        settings->removeFavouriteServer(server.address, server.queryPort);
    ++s_savedRevision;
    saveProfile();
}

bool serverDetails(const modernmenu::ServerRow& server, std::vector<modernmenu::StatLine>& lines,
                   std::vector<std::vector<std::string>>& players, std::string& mapImage)
{
    ui::ISwiffHost* h = host();
    ui::IServerBrowser* list = h ? h->getServerList(std::string("serverInfo")) : 0;
    if (!list)
        return false;
    list->reset();
    list->queryAddress(server.address, server.queryPort, false);
    list->update();
    const ui::ServerBrowserRecord* record = list->getRecord(server.address, server.queryPort, true, true);
    if (!record || record->entry.hostName.empty())
        return false;
    const ui::ServerBrowserEntry& entry = record->entry;
    const ui::ServerBrowserDetails& details = record->details;
    const auto add = [&lines](const char* label, const std::string& value) {
        modernmenu::StatLine line;
        line.label = label;
        line.value = value;
        lines.push_back(line);
    };
    const auto yes = [](bool value) { return std::string(value ? "Yes" : "No"); };
    // The level's own picture, when the map is installed.
    std::string directory = entry.mapName;
    for (char& c : directory)
        c = c == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (!directory.empty())
        mapImage = "game:Levels/" + directory + "/Info/loadmap.png";
    add("Server", entry.hostName);
    add("Address", entry.address + ":" + std::to_string(entry.hostPort));
    add("Map", entry.mapName + (entry.mapSize ? " (" + std::to_string(entry.mapSize) + ")" : std::string()));
    add("Mode", entry.gameMode);
    add("Mod", entry.gameVariant);
    add("Players", std::to_string(entry.numPlayers) + " / " + std::to_string(entry.maxPlayers));
    if (details.coopBotCount > 0)
        add("Bots", std::to_string(details.coopBotCount));
    add("Ping", std::to_string(server.ping));
    add("Version", entry.gameVersion);
    add("Password", yes(entry.password));
    add("Ranked", yes(entry.ranked));
    add("Dedicated", yes(entry.dedicated));
    add("Friendly fire", yes(details.friendlyFire));
    add("Time limit", details.timeLimit ? std::to_string(details.timeLimit / 60) + " min" : std::string("None"));
    add("Score limit", details.scoreLimit ? std::to_string(details.scoreLimit) : std::string("None"));
    add("Ticket ratio", std::to_string(details.ticketRatio) + " %");
    for (const ui::ServerBrowserPlayer& player : details.players)
    {
        std::vector<std::string> row;
        row.push_back(player.name);
        row.push_back(player.team == "1" ? details.team1 : player.team == "2" ? details.team2 : player.team);
        row.push_back(std::to_string(player.score));
        row.push_back(std::to_string(player.deaths));
        players.push_back(row);
    }
    return true;
}

void browse(const std::string& source)
{
    if (ui::IServerBrowser* list = browserList())
        list->stopUpdate();
    s_source = source;
    s_queries.clear();
    if (ui::IServerBrowser* list = browserList())
    {
        list->reset();
        if (source == "favourites" || source == "history")
            for (const GeneralServerEntry& entry : savedServers(source))
                s_queries.push_back(std::make_pair(entry.address, entry.queryPort));
        else
            list->startUpdate(true);           // SwiffHost::update drives it from here
    }
}

bool browsing()
{
    ui::IServerBrowser* list = browserList();
    return list && (!s_queries.empty() || list->isBrowsing());
}

bool serversPending() { return !s_queries.empty(); }

bool serverList(std::vector<modernmenu::ServerRow>& out, long long& revision)
{
    ui::IServerBrowser* list = browserList();
    if (!list)
        return false;
    // Saved servers are asked one per call: the query waits for the answer of that server.
    if (!s_queries.empty())
    {
        list->queryAddress(s_queries.back().first, s_queries.back().second, false);
        list->update();
        s_queries.pop_back();
    }
    ui::ServerBrowserRecordList* records = list->getRecords();
    if (!records)
        return false;
    const long long current = static_cast<long long>(records->revision) * 1000000
        + static_cast<long long>(s_savedRevision) * 1000 + static_cast<long long>(s_queries.size()) * 8
        + static_cast<long long>(s_source.size() % 8);
    if (current == revision)
        return false;
    revision = current;
    out.clear();
    IGeneralSettings* settings = general();
    if (s_source == "favourites" || s_source == "history")
    {
        // Every saved server has a row, also one that does not answer.
        for (const GeneralServerEntry& saved : savedServers(s_source))
        {
            modernmenu::ServerRow row;
            row.name = saved.name;
            row.address = saved.address;
            row.queryPort = saved.queryPort;
            for (const ui::ServerBrowserRecord& record : records->records)
                if (record.entry.address == saved.address && record.entry.queryPort == saved.queryPort
                    && record.entry.maxPlayers > 0)
                {
                    fillRow(record.entry, row);
                    row.noVehicles = record.details.noVehicles;
                }
            out.push_back(row);
        }
    }
    else
    {
        for (const ui::ServerBrowserRecord& record : records->records)
        {
            modernmenu::ServerRow row;
            fillRow(record.entry, row);
            row.noVehicles = record.details.noVehicles;
            out.push_back(row);
        }
    }
    for (modernmenu::ServerRow& row : out)
        row.favourite = settings && settings->isFavouriteServer(row.address, row.queryPort);
    std::stable_sort(out.begin(), out.end(), [](const modernmenu::ServerRow& a, const modernmenu::ServerRow& b) {
        return a.players != b.players ? a.players > b.players : a.ping < b.ping;
    });
    return true;
}

void joinListed(const modernmenu::ServerRow& server, const std::string& password)
{
    ui::ISwiffHost* h = host();
    if (!h)
        return;
    if (ui::IServerBrowser* list = browserList())
        list->stopUpdate();
    h->setJoinPassword(password);
    h->setFlagEC4(false);
    h->joinServer(server.address, server.hostPort, server.queryPort);
}

std::vector<modernmenu::ProfileRow> profiles()
{
    std::vector<modernmenu::ProfileRow> result;
    ILocalProfileManager* manager = localProfiles();
    if (!manager)
        return result;
    std::vector<LocalProfile> list;
    manager->getLocalProfiles(list, true);
    for (size_t i = 0; i < list.size(); ++i)
    {
        modernmenu::ProfileRow row;
        row.index = static_cast<int>(i);
        row.name = list[i].profileName.empty() ? list[i].nick : list[i].profileName;
        row.online = !list[i].gamespyNick.empty();
        row.password = list[i].password;
        result.push_back(row);
    }
    return result;
}

bool login(int index, const std::string& password, bool remember)
{
    ILocalProfileManager* manager = localProfiles();
    if (!manager || !manager->login(index, std::string(), password))
        return false;
    // As profile.loginOnlineAccount of the Flash menu does.
    if (!manager->getGamespyNick().empty())
        manager->setPassword(remember ? password : std::string(), true);
    saveProfile();
    return true;
}

bool createProfile(const std::string& name)
{
    ILocalProfileManager* manager = localProfiles();
    return manager && manager->createProfile(name, name);
}

void logOut()
{
    if (ui::ISwiffHost* h = host())
    {
        MenuEvent event;
        event.type = 13;                       // save the profile and log out
        h->pushEvent(event);
    }
}

bool leaderboard(int board, std::vector<modernmenu::ListItem>& out, std::string& reason)
{
    ui::ISwiffHost* h = host();
    if (!h || (board != 0 && board != 2 && board != 3))
        return false;
    std::unique_ptr<SwiffLeaderboardCache> cache(new SwiffLeaderboardCache());
    h->getLeaderboard(cache.get(), board, 1);
    const SwiffLeaderboardGroup<SwiffLeaderboardScoreRow>& group =
        board == 0 ? cache->overall : board == 2 ? cache->commander : cache->teamwork;
    for (const SwiffLeaderboardScoreRow& entry : group.rows)
    {
        modernmenu::ListItem row;
        row.id = entry.pid;
        row.image = rankImage(entry.playerRank);
        row.columns = { std::to_string(entry.n), entry.nick, std::to_string(entry.values[0]),
                        std::to_string(entry.values[1] / 3600) + " h " + std::to_string(entry.values[1] / 60 % 60) + " min" };
        out.push_back(row);
    }
    if (out.empty())
        reason = "The statistics server sent no list.";
    return !out.empty();
}

bool readGameFile(const std::string& path, std::string& data)
{
    std::string name = path;
    if (!io::fileManager->fileExists(name))
    {
        IBase* info = classManager->getSingleton(std::string("ModInfo"));
        const IModInfo::Mod* mod = info ? static_cast<IModInfo*>(info)->getCurrentMod() : 0;
        if (!mod)
            return false;
        name = mod->path + "/" + path;
        if (!io::fileManager->fileExists(name))
            return false;
    }
    io::IStream* stream = io::fileManager->open(name, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0);
    if (!stream)
        return false;
    const int size = stream->getAvailableBytes();
    bool read = size > 0 && size < 16 * 1024 * 1024;
    if (read)
    {
        data.resize(static_cast<size_t>(size));
        read = stream->read(&data[0], static_cast<unsigned int>(size)) == static_cast<unsigned int>(size);
    }
    stream->release();
    return read;
}

bool playerStats(modernmenu::StatTable& out, std::string& reason)
{
    IBase* base = classManager->getSingleton(std::string("ProfileManager"));
    IProfileManager* online = static_cast<IProfileManager*>(base);
    int id = 0;
    if (!online || !online->isLoggedIn() || !online->getProfileId(id) || !id)
    {
        reason = "Statistics need a logged in online account.";
        return false;
    }
    ui::ISwiffHost* h = host();
    SwiffPlayerStatsRecord record;
    if (!h || !h->getPlayerStatsRecord(id, record))
    {
        reason = "The statistics server did not answer.";
        return false;
    }
    const int deaths = record.deth > 0 ? record.deth : 1;
    char ratio[32];
    std::snprintf(ratio, sizeof(ratio), "%.2f", static_cast<double>(record.kill) / deaths);
    out.general = {
        { "Player", record.nick },
        { "Rank", localised(h->getRankName(record.rank), h->getRankName(record.rank)) },
        { "Score", text(record.scor) },
        { "Kills", text(record.kill) },
        { "Deaths", text(record.deth) },
        { "Kills per death", ratio },
        { "Wins", text(record.wins) },
        { "Losses", text(record.loss) },
        { "Flags captured", text(record.cpcp) },
        { "Heals", text(record.heal) },
        { "Revives", text(record.rviv) },
        { "Score per minute", record.ospm },
        { "Last battle", record.lbtl },
    };
    for (int kit = 0; kit < 7; ++kit)
    {
        out.kits.push_back({ kKitNames[kit], record.kits[kit].time, text(record.kits[kit].kills),
                             text(record.kits[kit].deaths) });
        out.kitImages.push_back(std::string("game:Menu/External/FlashMenu/images/kits/kit_") + kKitFiles[kit] + ".png");
    }
    out.rankImage = rankImage(record.rank);
    out.nick = record.nick;
    out.rankName = localised(h->getRankName(record.rank), h->getRankName(record.rank));
    out.nextRankName = localised(h->getRankName(record.rank + 1), h->getRankName(record.rank + 1));
    out.nextRankImage = rankImage(record.rank + 1);
    out.personal = {
        { "Global score", text(record.scor) }, { "Enlisted", record.jond }, { "Last Battle", record.lbtl },
        { "Commander", record.tcdr }, { "Squad Leader", record.tsql }, { "Squad Member", record.tsqm },
        { "Lone Wolf", record.tlwf },
    };
    return true;
}

} } } }

#endif
