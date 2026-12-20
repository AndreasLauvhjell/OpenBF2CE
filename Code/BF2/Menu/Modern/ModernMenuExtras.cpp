// [CHOSEN, not recovered] Modern menu: key bindings, online accounts, demos, mods, unlocks and
// awards, read and written through the same engine interfaces the Flash pages use.
#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(BF2_MODERN_MENU)

#include "ModernMenuData.h"

#include "../ISwiffHost.h"
#include "../../Core/ClassManager.h"
#include "../../Core/SmartItf.h"               // classManager
#include "../../Game/ControlSettings.h"
#include "../../Game/LocalProfileManager.h"
#include "../../Game/ProfileManager.h"
#include "../../Game/IModInfo.h"
#include "../../Game/AudioSettings.h"
#include "../../Game/VoipClient/BF2VoipClient.h"
#include "../../Game/DemoRecorder/DemoLibrary.h"
#include "../../Game/Persistence/PlayerAwards.h"
#include "../../Game/Persistence/PlayerUnlockInfo.h"
#include "../../Game/Persistence/PlayerUnlocks.h"
#include "../../Game/Main/BF2ClientSeams.h"    // g_controlSettings
#include "../../IO/Input/Input.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

namespace dice { namespace hfe { namespace modern { namespace data {
namespace {

IControlSettings* controls() { return static_cast<IControlSettings*>(g_controlSettings); }

ILocalProfileManager* localProfiles()
{
    return static_cast<ILocalProfileManager*>(classManager->getSingleton(std::string("LocalProfileManager")));
}

IProfileManager* onlineProfiles()
{
    return static_cast<IProfileManager*>(classManager->getSingleton(std::string("ProfileManager")));
}

ui::ISwiffHost* host()
{
    return static_cast<ui::ISwiffHost*>(classManager->getSingleton(std::string("SwiffHost")));
}

std::string utf8(const std::wstring& wide)
{
    if (wide.empty())
        return std::string();
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), 0, 0, 0, 0);
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), &result[0], size, 0, 0);
    return result;
}

// The game's text for a localisation key, or fallback when there is none.
} // namespace

std::string localised(const std::string& key, const std::string& fallback)
{
    ui::ISwiffHost* h = host();
    std::wstring wide;
    if (!key.empty() && h && h->getLocalizedString(wide, key) && !wide.empty())
        return utf8(wide);
    return fallback;
}

namespace {

// ---- key bindings ----

struct Action
{
    const char* map;
    int         input;
    bool        negative;
    const char* label;
    const char* section;                        // starts a block with this title; null: same block
    int         column;
};

#define INF "InfantryPlayerInputControlMap"
#define SHR "defaultPlayerInputControlMap"
#define GAM "defaultGameControlMap"
#define BF2_WEAPONS(M) { M, io::PIWeaponSelect1, false, "Weapon 1", 0, 0 }, { M, io::PIWeaponSelect2, false, "Weapon 2", 0, 0 }, \
    { M, io::PIWeaponSelect3, false, "Weapon 3", 0, 0 }, { M, io::PIWeaponSelect4, false, "Weapon 4", 0, 0 },                 \
    { M, io::PIWeaponSelect5, false, "Weapon 5", 0, 0 }, { M, io::PIWeaponSelect6, false, "Weapon 6", 0, 0 },                 \
    { M, io::PIWeaponSelect7, false, "Weapon 7", 0, 0 }, { M, io::PIWeaponSelect8, false, "Weapon 8", 0, 0 }
#define BF2_SEATS(M, C) { M, io::PIPositionSelect1, false, "Position 1", "Positions", C }, { M, io::PIPositionSelect2, false, "Position 2", 0, C }, \
    { M, io::PIPositionSelect3, false, "Position 3", 0, C }, { M, io::PIPositionSelect4, false, "Position 4", 0, C },          \
    { M, io::PIPositionSelect5, false, "Position 5", 0, C }, { M, io::PIPositionSelect6, false, "Position 6", 0, C },          \
    { M, io::PIPositionSelect7, false, "Position 7", 0, C }, { M, io::PIPositionSelect8, false, "Position 8", 0, C }
const Action kCommon[] = {
    { SHR, io::PIReload, false, "Reload", "Weapon", 0 }, { INF, io::PIFire, false, "Fire", 0, 0 },
    { INF, io::PIAltFire, false, "Alt-fire", 0, 0 }, { INF, io::PIDrop, false, "Pickup kit", 0, 0 },
    { INF, io::PIToggleWeapon, false, "Cycle weapons", 0, 0 }, BF2_WEAPONS(INF),
    { INF, io::PIWeaponSelect9, false, "Parachute", 0, 0 },
    { SHR, io::PIUse, false, "Enter/Exit", "Movement", 1 }, { INF, io::PIThrottle, false, "Forward", 0, 1 },
    { INF, io::PIThrottle, true, "Backward", 0, 1 }, { INF, io::PIYaw, false, "Strafe right", 0, 1 },
    { INF, io::PIYaw, true, "Strafe left", 0, 1 }, { SHR, io::PICrouch, false, "Crouch", 0, 1 },
    { INF, io::PILie, false, "Prone", 0, 1 }, { INF, io::PIAction, false, "Jump", 0, 1 },
    { INF, io::PISprint, false, "Sprint", 0, 1 }, BF2_SEATS(INF, 1),
    { GAM, io::GICreateSquad, false, "Create squad", "Squad info", 1 },
    { GAM, io::GIVoipPushToTalk, false, "Push to talk", "Communication", 2 }, { GAM, io::GISayAll, false, "Say all", 0, 2 },
    { GAM, io::GISayTeam, false, "Say team", 0, 2 }, { GAM, io::GISaySquad, false, "Say squad", 0, 2 },
    { GAM, io::GITacticalComm, false, "Main radio", 0, 2 }, { GAM, io::GIRadioComm, false, "Sec. radio", 0, 2 },
    { GAM, io::GIVoipUseLeaderChannel, false, "Com. channel", 0, 2 }, { GAM, io::GIYes, false, "Vote yes", 0, 2 },
    { GAM, io::GINo, false, "Vote no", 0, 2 },
    { GAM, io::GIMapSize, false, "Zoom map", "Miscellaneous", 2 }, { GAM, io::GIMapZoom, false, "Map", 0, 2 },
    { GAM, io::GIShowScoreboard, false, "Scoreboard", 0, 2 }, { GAM, io::GILeader, false, "Squad screen", 0, 2 },
    { SHR, io::PIToggleCameraMode, false, "Cycle camera", 0, 2 }, { GAM, io::GITogglePause, false, "Pause", 0, 2 },
    { GAM, io::GIScreenShot, false, "Screen shot", 0, 2 }, { GAM, io::GI3dMap, false, "3D map", 0, 2 },
};
#undef BF2_SEATS

// The vehicle pages have the rows, the order and the texts of the movie (mainMenu.swf, sprite 550).
// A text "KEY|fallback" is the game's localisation key.
#define BF2_ROW(M, IN, NEG, KEY, FALLBACK) { M, io::IN, NEG, "HEADER_" KEY "|" FALLBACK, 0, 0 }
#define BF2_ROW1(M, IN, NEG, KEY, FALLBACK) { M, io::IN, NEG, "HEADER_" KEY "|" FALLBACK, 0, 1 }
#define BF2_GUNS(M, G)                                                                                               \
    { M, io::PIFire, false, "HEADER_fire|Fire", "OPTIONS_2_" G "_weapon|Weapon", 0 },                                  \
    BF2_ROW(M, PIAltFire, false, "altfire", "Alt-fire"), BF2_ROW(M, PIToggleWeapon, false, "cycleweapons", "Cycle weapons"), \
    BF2_ROW(M, PIWeaponSelect1, false, "weapon1", "Weapon 1"), BF2_ROW(M, PIWeaponSelect2, false, "weapon2", "Weapon 2"),    \
    BF2_ROW(M, PIWeaponSelect3, false, "weapon3", "Weapon 3"), BF2_ROW(M, PIWeaponSelect4, false, "weapon4", "Weapon 4"),    \
    BF2_ROW(M, PIWeaponSelect5, false, "weapon5", "Weapon 5"), BF2_ROW(M, PIWeaponSelect6, false, "weapon6", "Weapon 6"),    \
    BF2_ROW(M, PIWeaponSelect7, false, "weapon7", "Weapon 7"), BF2_ROW(M, PIWeaponSelect8, false, "weapon8", "Weapon 8"),    \
    BF2_ROW(M, PIWeaponSelect9, false, "weapon9", "Weapon 9")
#define BF2_DRIVE(M, G)                                                                                              \
    { M, io::PIThrottle, false, "HEADER_accelerate|Accelerate", "OPTIONS_2_" G "_movement|Movement", 1 },             \
    BF2_ROW1(M, PIThrottle, true, "decelerate", "Decelerate"), BF2_ROW1(M, PIYaw, false, "steerright", "Steer right"), \
    BF2_ROW1(M, PIYaw, true, "steerleft", "Steer left")
#define BF2_FLY(M)                                                                                                   \
    BF2_ROW1(M, PIPitch, false, "pitchforward", "Pitch fwd"), BF2_ROW1(M, PIPitch, true, "pitchbackward", "Pitch back"), \
    BF2_ROW1(M, PIRoll, false, "rollright", "Roll right"), BF2_ROW1(M, PIRoll, true, "rollleft", "Roll left")
#define BF2_CAMERAS(M)                                                                                               \
    { M, io::PICameraMode1, false, "HEADER_firstperson|Cockpit", "OPTIONS_2_camera|Camera positions", 1 },            \
    BF2_ROW1(M, PICameraMode2, false, "behind", "Chase front"), BF2_ROW1(M, PICameraMode3, false, "infront", "Chase rear"), \
    BF2_ROW1(M, PICameraMode4, false, "static", "Fly by")
#define BF2_SEATS(M)                                                                                                 \
    { M, io::PIPositionSelect1, false, "HEADER_position1|Position 1", "OPTIONS_2_positions|Positions", 2 },           \
    { M, io::PIPositionSelect2, false, "HEADER_position2|Position 2", 0, 2 },                                          \
    { M, io::PIPositionSelect3, false, "HEADER_position3|Position 3", 0, 2 },                                          \
    { M, io::PIPositionSelect4, false, "HEADER_position4|Position 4", 0, 2 },                                          \
    { M, io::PIPositionSelect5, false, "HEADER_position5|Position 5", 0, 2 },                                          \
    { M, io::PIPositionSelect6, false, "HEADER_position6|Position 6", 0, 2 },                                          \
    { M, io::PIPositionSelect7, false, "HEADER_position7|Position 7", 0, 2 },                                          \
    { M, io::PIPositionSelect8, false, "HEADER_position8|Position 8", 0, 2 }

#define LND "LandPlayerInputControlMap"
#define AIR "AirPlayerInputControlMap"
#define HEL "HelicopterPlayerInputControlMap"
#define SEA "SeaPlayerInputControlMap"
const Action kLand[] = {
    BF2_GUNS(LND, "2"), BF2_DRIVE(LND, "2"), BF2_ROW1(LND, PISprint, false, "boost", "Boost"),
    BF2_ROW1(LND, PIFlareFire, false, "smoke", "Pop smoke"), BF2_CAMERAS(LND), BF2_SEATS(LND),
};
const Action kAir[] = {
    BF2_GUNS(AIR, "3"), BF2_DRIVE(AIR, "3"), BF2_FLY(AIR), BF2_ROW1(AIR, PISprint, false, "afterburner", "Afterburner"),
    BF2_ROW1(AIR, PIFlareFire, false, "flare", "Flares"), BF2_CAMERAS(AIR),
    BF2_ROW1(AIR, PIMouseLook, false, "mouselook", "Mouse look"), BF2_SEATS(AIR),
};
const Action kHeli[] = {
    BF2_GUNS(HEL, "4"), BF2_DRIVE(HEL, "4"), BF2_FLY(HEL), BF2_ROW1(HEL, PIFlareFire, false, "flare", "Flares"),
    BF2_CAMERAS(HEL), BF2_ROW1(HEL, PIMouseLook, false, "mouselook", "Mouse look"), BF2_SEATS(HEL),
};
const Action kSea[] = {
    BF2_GUNS(SEA, "5"), BF2_ROW(SEA, PIPitch, false, "openon", "Open/On"), BF2_ROW(SEA, PIPitch, true, "closeoff", "Close/Off"),
    BF2_DRIVE(SEA, "5"), BF2_CAMERAS(SEA), BF2_SEATS(SEA),
};

#undef BF2_ROW
#undef BF2_ROW1
#undef BF2_GUNS
#undef BF2_DRIVE
#undef BF2_FLY
#undef BF2_CAMERAS
#undef BF2_SEATS
#undef BF2_WEAPONS

struct Page
{
    const char*   map;                          // the tab of the page
    const Action* actions;
    size_t        count;
};

#define BF2_PAGE(map, table) { map, table, sizeof(table) / sizeof(table[0]) }
const Page kPages[] = {
    BF2_PAGE(INF, kCommon),
    BF2_PAGE(LND, kLand),
    BF2_PAGE(AIR, kAir),
    BF2_PAGE(HEL, kHeli),
    BF2_PAGE(SEA, kSea),
};
#undef BF2_PAGE
#undef INF
#undef SHR
#undef GAM
#undef LND
#undef AIR
#undef HEL
#undef SEA

// "KEY|fallback": the game's text. Anything else is the text itself.
std::string gameText(const std::string& text)
{
    const size_t bar = text.find('|');
    return bar == std::string::npos ? text : localised(text.substr(0, bar), text.substr(bar + 1));
}

const Page* currentPage()
{
    for (const Page& page : kPages)
        if (controlMapName() == page.map)
            return &page;
    return 0;
}

// Selects the control map of one action for the lifetime of the object; the tab stays chosen.
class ActionMap
{
public:
    explicit ActionMap(const std::string& map) : m_tab(controlMapName()) { setControlMapName(map); }
    ~ActionMap() { setControlMapName(m_tab); }

private:
    std::string m_tab;
};

bool isGameMap() { return controlMapName() == "defaultGameControlMap"; }

std::string bindingText(int input, bool negative, bool alternate)
{
    std::string key;
    std::wstring text;
    if (!controls()->getBindingDescription(0, input, alternate, negative, isGameMap(), key, text))
        return std::string();
    if (key.empty())
        return utf8(text);
    if (key == "CONTROLLER_None" || key == "CONTROLLER_")
        return std::string();
    std::string plain = key;
    for (size_t at = plain.find("CONTROLLER_"); at != std::string::npos; at = plain.find("CONTROLLER_"))
        plain.replace(at, 11, "");
    return localised(key, plain);
}

// ---- unlocks and awards ----

bool onlineId(int& id, std::string& reason)
{
    IProfileManager* online = onlineProfiles();
    id = 0;
    if (!online || !online->isLoggedIn() || !online->getProfileId(id) || !id)
    {
        reason = "This needs a logged in online account.";
        return false;
    }
    return true;
}

IDemoLibrary* demoLibrary()
{
    ui::ISwiffHost* h = host();
    return h ? static_cast<IDemoLibrary*>(h->getDemoLibrary()) : 0;   // the host also rescans
}

// The library without a rescan, for the progress text that is read every frame.
IDemoLibrary* s_downloads = 0;

const int kDemoVersion = 0xC51;                 // the version the retail demo list enables

std::vector<IModInfo::Mod> modList()
{
    std::vector<IModInfo::Mod> result;
    ui::ISwiffHost* h = host();
    int count = 0;
    if (!h || !h->getModCount(&count))
        return result;
    result.resize(count);
    for (int i = 0; i < count; ++i)
        h->getModAt(i, &result[i]);
    return result;
}

} // namespace

std::vector<modernmenu::BindingRow> bindingRows()
{
    std::vector<modernmenu::BindingRow> rows;
    const Page* page = currentPage();
    if (!page)
        return rows;
    std::string section;
    for (size_t i = 0; i < page->count; ++i)
    {
        const Action& action = page->actions[i];
        if (action.section)
            section = action.section;
        const ActionMap map(action.map);
        EditedControlMap edited;
        if (!edited.valid())
            continue;
        modernmenu::BindingRow row;
        row.input = action.input;
        row.negative = action.negative;
        row.label = gameText(action.label);
        row.map = action.map;
        row.section = gameText(section);
        row.column = action.column;
        row.primary = bindingText(action.input, action.negative, false);
        row.alternate = bindingText(action.input, action.negative, true);
        rows.push_back(row);
    }
    return rows;
}

std::string captureBinding(const std::string& map, int input, bool negative, bool alternate)
{
    const ActionMap scope(map);
    EditedControlMap edited;
    if (!edited.valid())
        return "This control map is missing.";
    const int result = controls()->mapNextInput(input, alternate, 0, negative, isGameMap());
    if (result == 0)
        return "Changed. Apply to keep it.";
    if (result == 1)
    {
        std::string other = controls()->getMappedInputName();
        if (!other.empty() && other[0] == '_')
            other.erase(0, 1);
        return "That key is already used in " + other + ".";
    }
    return "No key was pressed.";
}

void resetControls()
{
    if (!controls())
        return;
    controls()->setDefaults();
    ILocalProfileManager* manager = localProfiles();
    if (manager && manager->getCurrentProfile())
        manager->saveCurrentProfile();
}

std::string loginOnline(const std::string& id, const std::string& password, bool remember)
{
    ILocalProfileManager* manager = localProfiles();
    if (!manager || id.empty() || password.empty())
        return "Write the e-mail address or nick, and the password.";
    const bool done = id.find('@') != std::string::npos
                          ? manager->loginOnline(id, password, remember)
                          : manager->loginOnlineAlternate(id, password, remember);
    return done ? std::string() : std::string("The online login did not succeed.");
}

std::string createOnlineAccount(const std::string& nick, const std::string& email, const std::string& password,
                                const std::string& country, bool remember)
{
    ILocalProfileManager* manager = localProfiles();
    IProfileManager* online = onlineProfiles();
    ui::ISwiffHost* h = host();
    if (!manager || !online || !h)
        return "Accounts are not available.";
    if (manager->getCurrentProfile())
        return "Log out first.";
    if (nick.empty() || password.empty() || email.find('@') == std::string::npos)
        return "Write a nick, an e-mail address and a password.";
    const std::string land = country.empty() ? std::string("US") : country;
    if (!online->createOnlineAccount(nick, email, password, land)
        || !manager->createProfile(nick, nick))
        return "The account could not be created.";
    manager->setEmail(email);
    manager->setGamespyNick(nick);
    manager->setPassword(remember ? password : std::string(), false);
    manager->saveCurrentProfile();
    ProfileInformation info = ProfileInformation();
    info.email = email;
    info.country = land;
    online->setProfileInformation(info);
    return std::string();
}

std::vector<modernmenu::ListItem> demos()
{
    std::vector<modernmenu::ListItem> rows;
    IDemoLibrary* library = demoLibrary();
    if (!library)
        return rows;
    s_downloads = library;
    for (unsigned int i = 0; i < library->getNumEntries(); ++i)
    {
        const DemoLibraryEntry* entry = library->getEntry(i);
        modernmenu::ListItem row;
        row.id = static_cast<int>(i);
        row.enabled = entry->version == kDemoVersion;
        row.columns = { entry->name, entry->mapName, entry->dateTime };
        rows.push_back(row);
    }
    return rows;
}

void playDemo(int id)
{
    ui::ISwiffHost* h = host();
    IDemoLibrary* library = demoLibrary();
    const DemoLibraryEntry* entry = library && id >= 0 ? library->getEntry(id) : 0;
    if (!h || !entry || entry->version != kDemoVersion)
        return;
    MenuEvent event;
    event.type = 12;                                   // BF2Engine::playDemo
    event.args.push_back(entry->path);
    h->pushEvent(event);
}

void deleteDemo(int id)
{
    IDemoLibrary* library = demoLibrary();
    if (library && id >= 0 && library->getEntry(id))
        library->removeEntry(id);                      // deletes the file
}

std::vector<modernmenu::ListItem> bookmarks()
{
    std::vector<modernmenu::ListItem> rows;
    ILocalProfileManager* manager = localProfiles();
    if (!manager || !manager->getCurrentProfile())
        return rows;
    for (unsigned int i = 0; i < manager->getNumDemoBookmarks(); ++i)
    {
        const LocalDemoBookmark* bookmark = manager->getDemoBookmark(i);
        modernmenu::ListItem row;
        row.id = static_cast<int>(i);
        // server name, map name, date
        row.columns = { bookmark->field00, bookmark->field1c, bookmark->field54 };
        rows.push_back(row);
    }
    return rows;
}

std::string downloadBookmark(int id)
{
    ILocalProfileManager* manager = localProfiles();
    IDemoLibrary* library = demoLibrary();
    if (!manager || !library || id < 0 || id >= static_cast<int>(manager->getNumDemoBookmarks()))
        return "The demo cannot be downloaded.";
    const LocalDemoBookmark* bookmark = manager->getDemoBookmark(id);
    s_downloads = library;
    if (!library->download(bookmark->field00, bookmark->field38, bookmark->field1c))
        return "The download could not start.";
    library->setPendingBookmark(id);                   // the bookmark goes when the file is here
    return std::string();
}

void removeBookmark(int id)
{
    ILocalProfileManager* manager = localProfiles();
    if (manager && id >= 0 && id < static_cast<int>(manager->getNumDemoBookmarks()))
    {
        manager->removeDemoBookmark(id);
        manager->saveCurrentProfile();
    }
}

std::string downloadStatus()
{
    if (!s_downloads)
        return std::string();
    if (s_downloads->hasDownloadFailed())
        return "The download failed.";
    if (!s_downloads->isDownloading())
        return std::string();
    char percent[32];
    std::snprintf(percent, sizeof(percent), " %.0f %%", s_downloads->getDownloadProgress() * 100.0f);
    return "Downloading " + s_downloads->getDownloadName() + percent;
}

void cancelDownload()
{
    if (s_downloads && s_downloads->isDownloading())
        s_downloads->cancelDownload();
}

std::vector<modernmenu::Choice> countries()
{
    // The codes and the order of the retail country list (SwiffPlayer.cpp, s_countries); the names
    // come from the game's localisation. "--" is the gap after the four pinned countries.
    static const char* const kCodes =
        "US UK DE SE -- AF AL DZ AS AD AO AI AG AR AM AW AU AT AZ BH BD BB BY BE BZ BJ BM BT BO BA BW BV BR "
        "IO BN BG BF BI KH CM CA CV KY CF TD CL CN CX CC CO KM CG CK CR HR CU CY CZ DK DJ DM DO EC EG SV GQ "
        "ER EE ET FK FO FJ FI FR GF PF GA GM GE GH GI GR GL GD GP GU GT GN GW GY HT HM HN HK HU IS IN ID IR "
        "IQ IE IL IT JM JP JO KZ KE KI KW KG LA LV LB LS LR LY LI LT LU MO MK MG MW MY MV ML MT MH MQ MR MU "
        "YT MX FM MD MC MN MS MA MZ MM NA NR NP AN NL NC NZ NI NE NG NU NF KP MP NO OM PK PW PA PG PY PE PH "
        "PN PL PT PR QA RE RO RU RW GS EH SM ST SA SN SC SL SG SK SI SB SO ZA KR ES LK KN LC SH PM SD SR SJ "
        "SZ CH SY TW TJ TZ TH TP TG TO TT TN TR TM TC TV UM UG UA AE UY UZ VU VA VE VN VG VI WF YE YU ZM ZR "
        "ZW ";
    std::vector<modernmenu::Choice> result;
    for (const char* at = kCodes; at[0] && at[1]; at += 3)
    {
        const std::string code(at, 2);
        modernmenu::Choice choice;
        if (code != "--")
        {
            choice.value = code;
            choice.label = localised("COUNTRY_" + code, code);
        }
        result.push_back(choice);
    }
    return result;
}

// The voice test of the retail audio page (dice.bf2.Sound voipStartTest / voipStopTest): the game
// sounds are muted, the capture loops back to the playback and the gate stays open.
static bool s_micTest = false;

static BF2VoipClient* voipClient()
{
    void* client = classManager->getSingleton(std::string("Bf2VoipClient"));
    return static_cast<BF2VoipClient*>(client);
}

bool micTest(bool on)
{
    if (on == s_micTest)
        return s_micTest;
    ui::ISwiffHost* h = host();
    BF2VoipClient* client = voipClient();
    IAudioSettings* settings = static_cast<IAudioSettings*>(classManager->getSingleton(std::string("AudioSettings")));
    if (!h || !client || !settings)
        return s_micTest = false;
    if (on)
    {
        if (!client->isTesting() && !client->isActive() && !client->startTest(3, true))
            return false;
        client->setPlaybackVolume(settings->getVoipPlaybackVolume());
        client->setCaptureVolume(settings->getVoipCaptureVolume());
        client->mixerSetBoost(settings->getVoipBoostEnabled());
        h->slot18C(1);                                          // mute the game sounds
        client->setLocalLoopback(true);
        client->setCaptureThreshold(0.0f);
    }
    else
    {
        h->slot18C(0);
        client->setLocalLoopback(false);
        client->setCaptureThreshold(settings->getVoipCaptureThreshold());
    }
    return s_micTest = on;
}

float micLevel()
{
    BF2VoipClient* client = voipClient();
    double level = 0.0;
    if (!s_micTest || !client || !client->getCaptureLevel(&level))
        return 0.0f;
    return static_cast<float>(level);
}

std::vector<modernmenu::ListItem> mods()
{
    std::vector<modernmenu::ListItem> rows;
    ui::ISwiffHost* h = host();
    if (!h)
        return rows;
    const std::string current = h->getModName();
    const std::vector<IModInfo::Mod> list = modList();
    for (size_t i = 0; i < list.size(); ++i)
    {
        modernmenu::ListItem row;
        row.id = static_cast<int>(i);
        row.enabled = list[i].name != current;         // the running mod cannot be activated again
        row.extra = !list[i].url.empty();
        std::string folder = list[i].path.empty() ? list[i].name : list[i].path;
        const size_t slash = folder.find_last_of("/\\");
        if (slash != std::string::npos)
            folder.erase(0, slash + 1);
        row.columns = { folder,
                        list[i].title.empty() ? list[i].name : localised(list[i].title, list[i].title),
                        list[i].version,
                        list[i].url,
                        localised(list[i].desc, list[i].desc),
                        list[i].logo.empty() ? std::string() : "game:" + list[i].path + "/" + list[i].logo };
        rows.push_back(row);
    }
    return rows;
}

void activateMod(int id)
{
    ui::ISwiffHost* h = host();
    const std::vector<IModInfo::Mod> list = modList();
    if (h && id >= 0 && id < static_cast<int>(list.size()))
        h->requestActivateMod(&list[id].path);
}

void modHomepage(int id)
{
    ui::ISwiffHost* h = host();
    const std::vector<IModInfo::Mod> list = modList();
    if (h && id >= 0 && id < static_cast<int>(list.size()))
        h->requestBrowseModHomepage(&list[id]);
}

bool unlocks(int pid, std::vector<modernmenu::ListItem>& out, int& available, std::string& reason)
{
    int profile = 0;
    ui::ISwiffHost* h = host();
    if (!onlineId(profile, reason) || !h)
        return false;
    IPlayerUnlocks::UnlockCache cache;
    cache.field0 = static_cast<int>(std::time(0));
    cache.field4 = cache.available = cache.selected = 0;
    const bool own = !pid || pid == profile;           // another player: look, do not unlock
    if (!h->getUnlocks(own ? profile : pid, &cache))
    {
        reason = "The statistics server did not answer.";
        return false;
    }
    available = own ? cache.available : 0;
    std::vector<IPlayerUnlockInfo::Item> definitions;
    static_cast<IPlayerUnlockInfo*>(h->getPlayerUnlockInfo())->getItems(definitions);
    for (const IPlayerUnlocks::Item& item : cache.items)
        for (const IPlayerUnlockInfo::Item& definition : definitions)
            if (static_cast<int>(definition.id) == item.id)
            {
                modernmenu::ListItem row;
                row.id = item.id;
                row.enabled = own && item.status == 0 && cache.available > 0;
                row.image = "game:Objects/Weapons/handheld/" + definition.name + "/info/weaponIcon.png";
                row.columns = { localised(definition.name, definition.name),
                                item.status == 1 ? "Unlocked" : "Locked", definition.name };
                out.push_back(row);
                break;
            }
    return true;
}

std::string unlock(int id)
{
    int profile = 0;
    std::string reason;
    ui::ISwiffHost* h = host();
    if (!onlineId(profile, reason) || !h)
        return reason;
    if (!static_cast<IPlayerUnlocks*>(h->getPlayerUnlocks())->setUnlocks(profile, id))
        return "The weapon could not be unlocked.";
    h->clearLastFetchId();
    h->fetchUnlocks(profile);                          // the cache is kept for an hour otherwise
    return "Unlocked.";
}

} } } }

#endif
