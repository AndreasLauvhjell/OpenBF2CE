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
std::string localised(const std::string& key, const std::string& fallback)
{
    ui::ISwiffHost* h = host();
    std::wstring wide;
    if (!key.empty() && h && h->getLocalizedString(wide, key) && !wide.empty())
        return utf8(wide);
    return fallback;
}

// ---- key bindings ----

struct Action
{
    int         input;
    bool        negative;
    const char* label;
};

#define BF2_WEAPONS { io::PIWeaponSelect1, false, "Weapon 1" }, { io::PIWeaponSelect2, false, "Weapon 2" }, \
    { io::PIWeaponSelect3, false, "Weapon 3" }, { io::PIWeaponSelect4, false, "Weapon 4" },                 \
    { io::PIWeaponSelect5, false, "Weapon 5" }, { io::PIWeaponSelect6, false, "Weapon 6" },                 \
    { io::PIWeaponSelect7, false, "Weapon 7" }, { io::PIWeaponSelect8, false, "Weapon 8" },                 \
    { io::PIWeaponSelect9, false, "Weapon 9" }, { io::PIToggleWeapon, false, "Next weapon" }
#define BF2_SEATS { io::PIPositionSelect1, false, "Seat 1" }, { io::PIPositionSelect2, false, "Seat 2" },   \
    { io::PIPositionSelect3, false, "Seat 3" }, { io::PIPositionSelect4, false, "Seat 4" },                 \
    { io::PIPositionSelect5, false, "Seat 5" }, { io::PIPositionSelect6, false, "Seat 6" },                 \
    { io::PIPositionSelect7, false, "Seat 7" }, { io::PIPositionSelect8, false, "Seat 8" }
#define BF2_CAMERAS { io::PICameraMode1, false, "Camera 1" }, { io::PICameraMode2, false, "Camera 2" },     \
    { io::PICameraMode3, false, "Camera 3" }, { io::PICameraMode4, false, "Camera 4" }

const Action kInfantry[] = {
    { io::PIThrottle, false, "Move forward" }, { io::PIThrottle, true, "Move back" },
    { io::PIYaw, true, "Move left" }, { io::PIYaw, false, "Move right" },
    { io::PIFire, false, "Fire" }, { io::PIAltFire, false, "Alternate fire / aim" },
    { io::PIAction, false, "Jump" }, { io::PISprint, false, "Sprint" }, { io::PILie, false, "Prone" },
    { io::PIDrop, false, "Drop kit" }, BF2_WEAPONS, BF2_SEATS, BF2_CAMERAS,
};
const Action kLand[] = {
    { io::PIThrottle, false, "Accelerate" }, { io::PIThrottle, true, "Brake / reverse" },
    { io::PIYaw, true, "Steer left" }, { io::PIYaw, false, "Steer right" },
    { io::PIFire, false, "Fire" }, { io::PIAltFire, false, "Alternate fire" },
    { io::PISprint, false, "Boost" }, { io::PIFlareFire, false, "Smoke / flares" },
    BF2_WEAPONS, BF2_SEATS, BF2_CAMERAS,
};
const Action kAir[] = {
    { io::PIThrottle, false, "Throttle up" }, { io::PIThrottle, true, "Throttle down" },
    { io::PIYaw, true, "Yaw left" }, { io::PIYaw, false, "Yaw right" },
    { io::PIPitch, false, "Pitch (axis, first way)" }, { io::PIPitch, true, "Pitch (axis, other way)" },
    { io::PIRoll, true, "Roll left" }, { io::PIRoll, false, "Roll right" },
    { io::PIFire, false, "Fire" }, { io::PIAltFire, false, "Alternate fire" },
    { io::PIMouseLook, false, "Free look" }, { io::PISprint, false, "Boost" },
    { io::PIFlareFire, false, "Flares" }, BF2_WEAPONS, BF2_SEATS, BF2_CAMERAS,
};
const Action kSea[] = {
    { io::PIThrottle, false, "Accelerate" }, { io::PIThrottle, true, "Reverse" },
    { io::PIYaw, true, "Steer left" }, { io::PIYaw, false, "Steer right" },
    { io::PIPitch, false, "Pitch up" }, { io::PIPitch, true, "Pitch down" },
    { io::PIFire, false, "Fire" }, { io::PIAltFire, false, "Alternate fire" },
    { io::PISprint, false, "Boost" }, BF2_WEAPONS, BF2_SEATS, BF2_CAMERAS,
};
const Action kShared[] = {                      // defaultPlayerInputControlMap
    { io::PIUse, false, "Enter / use" }, { io::PIReload, false, "Reload" },
    { io::PICrouch, false, "Crouch" }, { io::PIToggleCameraMode, false, "Change camera" },
    { io::PINextItem, false, "Next item" }, { io::PIPrevItem, false, "Previous item" },
};
const Action kGame[] = {                        // defaultGameControlMap
    { io::GIShowScoreboard, false, "Scoreboard" }, { io::GIMapSize, false, "Minimap size" },
    { io::GIMapZoom, false, "Minimap zoom" }, { io::GI3dMap, false, "3D map" },
    { io::GISayAll, false, "Chat: all" }, { io::GISayTeam, false, "Chat: team" },
    { io::GISaySquad, false, "Chat: squad" }, { io::GITacticalComm, false, "Commo rose" },
    { io::GIRadioComm, false, "Radio commands" }, { io::GIVoipPushToTalk, false, "Talk to squad" },
    { io::GIVoipUseLeaderChannel, false, "Talk to commander" }, { io::GIYes, false, "Accept" },
    { io::GINo, false, "Decline" }, { io::GICreateSquad, false, "Create squad" },
    { io::GILeader, false, "Commander screen" }, { io::GIScreenShot, false, "Screenshot" },
    { io::GITogglePause, false, "Pause" },
};

#undef BF2_WEAPONS
#undef BF2_SEATS
#undef BF2_CAMERAS

struct Page
{
    const char*   map;
    const Action* actions;
    size_t        count;
};

#define BF2_PAGE(map, table) { map, table, sizeof(table) / sizeof(table[0]) }
const Page kPages[] = {
    BF2_PAGE("InfantryPlayerInputControlMap", kInfantry),
    BF2_PAGE("LandPlayerInputControlMap", kLand),
    BF2_PAGE("AirPlayerInputControlMap", kAir),
    BF2_PAGE("HelicopterPlayerInputControlMap", kAir),
    BF2_PAGE("SeaPlayerInputControlMap", kSea),
    BF2_PAGE("defaultPlayerInputControlMap", kShared),
    BF2_PAGE("defaultGameControlMap", kGame),
};
#undef BF2_PAGE

const Page* currentPage()
{
    for (const Page& page : kPages)
        if (controlMapName() == page.map)
            return &page;
    return 0;
}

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
    EditedControlMap edited;
    if (!page || !edited.valid())
        return rows;
    for (size_t i = 0; i < page->count; ++i)
    {
        const Action& action = page->actions[i];
        modernmenu::BindingRow row;
        row.input = action.input;
        row.negative = action.negative;
        row.label = action.label;
        row.primary = bindingText(action.input, action.negative, false);
        row.alternate = bindingText(action.input, action.negative, true);
        rows.push_back(row);
    }
    return rows;
}

std::string captureBinding(int input, bool negative, bool alternate)
{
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
        row.columns = { list[i].title.empty() ? list[i].name : localised(list[i].title, list[i].title),
                        list[i].version };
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

bool unlocks(std::vector<modernmenu::ListItem>& out, int& available, std::string& reason)
{
    int profile = 0;
    ui::ISwiffHost* h = host();
    if (!onlineId(profile, reason) || !h)
        return false;
    IPlayerUnlocks::UnlockCache cache;
    cache.field0 = static_cast<int>(std::time(0));
    cache.field4 = cache.available = cache.selected = 0;
    if (!h->getUnlocks(profile, &cache))
    {
        reason = "The statistics server did not answer.";
        return false;
    }
    available = cache.available;
    std::vector<IPlayerUnlockInfo::Item> definitions;
    static_cast<IPlayerUnlockInfo*>(h->getPlayerUnlockInfo())->getItems(definitions);
    for (const IPlayerUnlocks::Item& item : cache.items)
        for (const IPlayerUnlockInfo::Item& definition : definitions)
            if (static_cast<int>(definition.id) == item.id)
            {
                modernmenu::ListItem row;
                row.id = item.id;
                row.enabled = item.status == 0 && cache.available > 0;
                row.image = "game:Menu/HUD/Texture/Ingame/Weapons/Icons/Hud/Selection/" + definition.name + ".tga";
                row.columns = { localised(definition.name, definition.name),
                                item.status == 1 ? "Unlocked" : "Locked" };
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

bool awards(std::vector<modernmenu::ListItem>& out, std::string& reason)
{
    int profile = 0;
    ui::ISwiffHost* h = host();
    if (!onlineId(profile, reason) || !h)
        return false;
    IPlayerAwards::AwardList list = IPlayerAwards::AwardList();
    if (!h->getCachedAwards(profile, &list))
    {
        reason = "The statistics server did not answer.";
        return false;
    }
    for (const IPlayerAwards::Award& award : list.awards)
    {
        const time_t when = static_cast<time_t>(award.when);
        modernmenu::ListItem row;
        row.id = award.id;
        row.image = "game:Menu/External/FlashMenu/images/awards/front/AWARD_NAME_" + std::to_string(award.id)
                  + (award.type == 1 ? "_" + std::to_string(award.level) : std::string()) + ".png";
        row.columns = { localised(award.name, award.name.empty() ? std::to_string(award.id) : award.name),
                        award.type == 1 ? std::to_string(award.level) : std::string(), h->formatDate(&when) };
        out.push_back(row);
    }
    if (out.empty())
        reason = "No awards yet.";
    return true;
}

} } } }

#endif
