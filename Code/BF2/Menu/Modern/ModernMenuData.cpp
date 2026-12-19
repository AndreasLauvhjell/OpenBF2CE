// [CHOSEN, not recovered] Modern menu: see ModernMenuData.h.
#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(BF2_MODERN_MENU)

#include "ModernMenuData.h"

#include "../ISwiffHost.h"
#include "../IServerBrowser.h"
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

ui::IServerBrowser* browserList()
{
    ui::ISwiffHost* h = host();
    return h ? h->getServerList(s_source) : 0;
}

const char* const kKitNames[7] = { "Anti-tank", "Assault", "Engineer", "Medic", "Spec Ops", "Support", "Sniper" };

} // namespace

const std::string& controlMapName() { return s_controlMap; }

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

void browse(const std::string& source)
{
    if (ui::IServerBrowser* list = browserList())
        list->stopUpdate();
    s_source = source;
    if (ui::IServerBrowser* list = browserList())
    {
        list->reset();
        list->startUpdate(true);               // SwiffHost::update drives it from here
    }
}

bool browsing()
{
    ui::IServerBrowser* list = browserList();
    return list && list->isBrowsing();
}

bool serverList(std::vector<modernmenu::ServerRow>& out, long long& revision)
{
    ui::IServerBrowser* list = browserList();
    ui::ServerBrowserRecordList* records = list ? list->getRecords() : 0;
    if (!records)
        return false;
    const long long current = static_cast<long long>(records->revision) * 8 + static_cast<long long>(s_source.size() % 8);
    if (current == revision)
        return false;
    revision = current;
    out.clear();
    for (const ui::ServerBrowserRecord& record : records->records)
    {
        modernmenu::ServerRow row;
        row.name = record.entry.hostName;
        row.map = record.entry.mapName;
        row.mode = record.entry.gameMode;
        row.address = record.entry.address;
        row.players = record.entry.numPlayers;
        row.maxPlayers = record.entry.maxPlayers;
        row.ping = record.entry.ping;
        row.queryPort = record.entry.queryPort;
        row.hostPort = record.entry.hostPort;
        row.password = record.entry.password;
        out.push_back(row);
    }
    std::stable_sort(out.begin(), out.end(), [](const modernmenu::ServerRow& a, const modernmenu::ServerRow& b) {
        return a.players != b.players ? a.players > b.players : a.ping < b.ping;
    });
    if (out.size() > 200)
        out.resize(200);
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
        result.push_back(row);
    }
    return result;
}

bool login(int index, const std::string& password)
{
    ILocalProfileManager* manager = localProfiles();
    if (!manager || !manager->login(index, std::string(), password))
        return false;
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
        { "Rank", h->getRankName(record.rank) },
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
        out.kits.push_back({ kKitNames[kit], record.kits[kit].time, text(record.kits[kit].kills),
                             text(record.kits[kit].deaths) });
    return true;
}

} } } }

#endif
