// [INFERRED] split of the attested Menu/BF2HudManager.cpp.
// BF2.exe 753DE0, all 5845 bytes read.
#include "BF2HudManager.h"
#if !DEDICATED
#include "HudChat.h"                                // fitsOnOneRow, grouped kill lines
#include "HudColors.h"
#include "HudKitSelection.h"
#include "HudQuestionManager.h"
#include "InlineIcon.h"                             // [CHOSEN, not recovered] kill feed icons
#include "Ref2System.h"
#include "../Core/Debug.h"
#include "../Core/Ids.h"
#include "../Core/StringUtil.h"
#include "../Core/TempLog.h"                      // [TEMP killfeed] openbf2.debug.log
#include "../Game/Common/HeadMaterial.h"            // [CHOSEN, not recovered] isHeadMaterial
#include "../Game/Common/OpenBF2Channel.h"          // [CHOSEN, not recovered] kill distance
#include "../Game/HudInformationLayer.h"
#include "../Game/IGame.h"
#include "../Game/IGameLogic.h"
#include "../Game/Main/BF2ClientSeams.h"
#include "../Game/Main/KillfeedSettings.h"          // [CHOSEN, not recovered] openbf2.hud.killfeed*
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Game/Objects/IPlayer.h"
#include "../Game/Objects/IPlayerControlObjectTemplate.h"   // [CHOSEN, not recovered] per-type vehicle icons
#include "../Game/Objects/VehicleHudCompTemplate.h"
#include "../Game/Objects/WeaponHudCompTemplate.h"
// [CHOSEN, not recovered] the headshot cue's choice: weapon, projectile material and victim kit
#include "../Game/Objects/GenericFireArmTemplate.h"
#include "../Game/Objects/Base/SimpleObjectTemplate.h"
#include "../Game/Objects/ISoldier.h"
#include "../Game/Objects/Game/Kit.h"
#include "../Physics/Material.h"
#include "../IO/Console/Console.h"
#include "../IO/File/FileManager.h"                  // [CHOSEN, not recovered] per-type vehicle icons
#include "../IO/Network/NetworkManager.h"
#include "../Scene/Object/PlayerManager.h"
#include "../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../Sound/BfSound.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace dice { namespace hfe {
extern IGameLogic* gameLogic;
extern hud::BF2HudManager* hudManager;
// The engine's vehicle type writer (Game/Objects/Game/ModuleWorldObjTemplGame.cpp), declared here as
// Menu/HudConsoleBindings.cpp declares its reader. [CHOSEN, not recovered] used for per-type kill feed icons.
namespace world { std::ostream& operator<<(std::ostream&, VehicleType); }
namespace hud {
namespace {
// Scalar payload reads retain the shipped unaligned accesses. In particular,
// event 14 falls through to 3 without acquiring a KilledByData object lifetime.
template<class T> T eventValue(const void* data, unsigned offset = 0)
{
    T value;
    std::memcpy(&value, static_cast<const unsigned char*>(data) + offset, sizeof(value));
    return value;
}
const char* const hudSource = "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\Menu\\BF2HudManager.cpp";

// [CHOSEN, not recovered] Team colour tokens for kill messages. #PLAYERCOLOR#, #PLAYERCOLOR1# and
// #PLAYERCOLOR2# expand to the four RGBA digits of a section-sign colour escape (Menu/ColorEscape.h).
// A player who would get HudChat's commander or squad row tint gets that palette colour, so the
// retail squad highlight survives; otherwise the retail chat blue for the local player's team, the
// chat red for any other team, white without a local player. Retail strings contain no such token, so they are unchanged.
std::string colorDigits(const meme::Color& color)
{
    const float channels[4] = {color.r, color.g, color.b, color.a};
    std::string digits;
    for (float channel : channels) {
        int value = static_cast<int>(channel * 15.0f + 0.5f);
        if (value < 0) value = 0;
        if (value > 15) value = 15;
        digits += "0123456789ABCDEF"[value];
    }
    return digits;
}

std::string teamColorDigits(world::IPlayer* local, int team)
{
    if (!local) return "FFFF";
    // The retail chat palette: entry 2 is the friendly blue, entry 1 the enemy red.
    return colorDigits(defaultChatColors[team == local->getTeam() ? 2 : 1]);
}

// [CHOSEN, not recovered] A commander's name in a kill line: yellow for the local team's commander, the team
// colour for the enemy's. openbf2.hud.killfeed.enemycommandercolor 1 makes the enemy's yellow too.
std::string commanderColorDigits(world::IPlayer* local, int playerTeam, int team)
{
    if (local && local->getTeam() != playerTeam && !killfeed_settings::killfeedEnemyCommanderColor())
        return teamColorDigits(local, team);
    return colorDigits(commanderChatColor);
}

// Mirrors the tint rule in HudChat::selectPlayerColors for one player.
std::string playerColorDigits(world::IPlayer* local, world::IPlayer* player, int team)
{
    // [TEMP killfeed] the colour a commander's name gets in a kill line; removed after the in-game test.
    if (player && player->getIsCommander() && ::dice::hfe::templog::enabled()) {
        std::fprintf(stderr, "[TEMP killfeed] commandercolour player=%d team=%d localteam=%d colour=%s\n",
                     static_cast<int>(player->getId()), static_cast<int>(player->getTeam()),
                     local ? static_cast<int>(local->getTeam()) : -1,
                     commanderColorDigits(local, player->getTeam(), team).c_str());
        std::fflush(stderr);
    }
    if (player && player->getIsCommander())
        return commanderColorDigits(local, player->getTeam(), team);
    if (local && player && player->getSquadId() != 0 && local->getTeam() == player->getTeam()
        && (local->getSquadId() == player->getSquadId()
            || (local->getIsCommander() && player->getIsSquadLeader())))
        return colorDigits(squadChatColors[1]); // entry 0 is white; 1..3 hold the green
    return teamColorDigits(local, team);
}

// [CHOSEN, not recovered] OpenBF2 kill detail: " HEADSHOT", " 123 m" or both, appended to the weapon of a
// kill feed line and to the "you killed" line (openbf2.hud.killfeed.headshot.show / killfeedDistance,
// Game/Main/KillfeedSettings.h). Not in retail.
// - HEADSHOT: KilledByData +4 holds the surface material of the killing hit, which retail sends to
//   every client but never reads. The test is isHeadMaterial (Game/Common/HeadMaterial.h).
// - Distance: an OpenBF2 server sends it over the extension channel right before the kill event
//   (openbf2_channel::MSG_KILL_DISTANCE); whole metres, truncated like the range finder.

// What a kill event adds to its lines. Only read for event 3: event 14 falls through with a two-byte
// payload.
struct KillDetail
{
    bool  headshot;      // killing hit on Human_head and openbf2.hud.killfeed.headshot.show on
    bool  headHit;       // killing hit on Human_head, whatever the display setting
    bool  hasDistance;   // the server sent a distance and openbf2.hud.killfeed.distance.show on
    float metres;
    bool  vehicleDestroyed;         // the kill destroyed the victim's vehicle (openbf2.hud.killfeed.destroyedvehicle.show on)
    bool  vehicleHit;               // the server said the kill destroyed the victim's vehicle, whatever the display
    unsigned int vehicleTemplateId; // that vehicle's template
    bool  wallbang;      // [CHOSEN, not recovered] the server marked a bullet through a wall (openbf2.hud.killfeed.wallbang.show on)
    bool  ricochet;      // [CHOSEN, not recovered] the server marked a ricocheted bullet (openbf2.hud.killfeed.ricochet.show on)
    bool  vehicleExplosion;           // [CHOSEN, not recovered] the blast of a destroyed vehicle did it
                                      // (MSG_KILL_EXPLOSION, openbf2.hud.killfeed.vehicleexplosion.show on)
    unsigned int explosionTemplateId; // [CHOSEN, not recovered] that vehicle's template
};

// [CHOSEN, not recovered] openbf2.hud.killfeed.destroyedvehicle.show: the lexicon key of a destroyed vehicle's name, the
// same ObjectTemplate.vehicleHud.hudName the kill line's #WEAPON# uses for vehicle kills. A template
// without a vehicle HUD (some emplacements) falls back to its template name.
std::string destroyedVehicleNameKey(unsigned int templateId)
{
    world::IObjectTemplate* vehicle = world::objectTemplateManager->getTemplate(templateId);
    if (!vehicle) return std::string();
    auto* component = vehicle->queryComponent(world::IID_IVehicleHudCompTemplate);
    if (component) {
        const std::string name = static_cast<world::VehicleHudCompTemplate*>(component)->getHudName();
        if (!name.empty()) return name;
    }
    return vehicle->getName();
}

std::string vehicleTypeIconSuffix(unsigned int templateId);

// Always takes the stored distance, so it never waits for a later kill of the same victim.
KillDetail readKillDetail(const void* data)
{
    const unsigned int killerId = eventValue<unsigned char>(data);
    const unsigned int victimId = eventValue<unsigned char>(data, 1);
    const unsigned int material = eventValue<unsigned short>(data, 4);
    KillDetail detail;
    detail.metres = 0.0f;
    detail.vehicleDestroyed = false;
    detail.vehicleHit = false;
    detail.vehicleTemplateId = 0;
    unsigned char shotFlags = 0;
    const bool sent = openbf2_channel::clientTakeKillDistance(victimId, killerId, detail.metres, shotFlags);
    detail.wallbang = (shotFlags & openbf2_channel::kKillDistanceWallbang) && killfeed_settings::killfeedWallbang();
    detail.ricochet = (shotFlags & openbf2_channel::kKillDistanceRicochet) && killfeed_settings::killfeedRicochet();
    const bool head = isHeadMaterial(material);
    detail.headHit = head;
    detail.headshot = head && killfeed_settings::killfeedHeadshot();
    // [CHOSEN, not recovered] A commander's kill is an artillery kill: the shell starts far from the victim, so
    // its distance is not a shot distance (killfeed-artillery-kill-rule.md) and shows only with
    // openbf2.hud.killfeed.artillerydistance 1.
    world::IPlayer* const shooter = world::playerManager->getPlayerFromId(static_cast<int>(killerId));
    const bool commanderKill = shooter && shooter->getIsCommander();
    detail.hasDistance = sent && (!commanderKill || killfeed_settings::killfeedArtilleryDistance())
        && killfeed_settings::killfeedDistance();
    // [TEMP killfeed] an artillery kill with its distance from the server; removed after the in-game test.
    if (sent && commanderKill && ::dice::hfe::templog::enabled()) {
        std::fprintf(stderr, "[TEMP killfeed] artillery killer=%u victim=%u metres=%.1f shown=%d\n", killerId, victimId,
                     static_cast<double>(detail.metres), detail.hasDistance ? 1 : 0);
        std::fflush(stderr);
    }
    unsigned int vehicleTemplateId = 0;
    const bool destroyed = openbf2_channel::clientTakeKillVehicle(victimId, killerId, vehicleTemplateId);
    detail.vehicleDestroyed = destroyed && killfeed_settings::killfeedVehicle();
    detail.vehicleTemplateId = vehicleTemplateId;
    detail.vehicleHit = destroyed;
    unsigned int explosionTemplateId = 0;
    detail.vehicleExplosion = openbf2_channel::clientTakeKillExplosion(victimId, killerId, explosionTemplateId)
        && killfeed_settings::killfeedVehicleExplosion();
    detail.explosionTemplateId = explosionTemplateId;
    if (explosionTemplateId && ::dice::hfe::templog::enabled()) {
        // [TEMP killfeed] the vehicle explosion kill and its icon type; removed after the in-game test.
        std::fprintf(stderr, "[TEMP killfeed] vehicleexplosion killer=%u victim=%u template=%u type=%s shown=%d\n",
                     killerId, victimId, explosionTemplateId, vehicleTypeIconSuffix(explosionTemplateId).c_str(),
                     detail.vehicleExplosion ? 1 : 0);
        std::fflush(stderr);
    }
    return detail;
}

// The inline icon escape for a texture, or an empty string when icons are off or the texture is missing.
std::wstring inlineIconText(dice::meme::System* system, const std::string& path)
{
    if (!system) return std::wstring();
    const int slot = dice::meme::registerInlineIcon(system, path);
    return slot >= 0 ? dice::meme::inlineIconEscape(slot) : std::wstring();
}

// Replaces every token in text (std::wstring::replace on each hit).
std::wstring replaceAll(std::wstring text, const std::wstring& token, const std::wstring& value)
{
    for (std::wstring::size_type at = text.find(token); at != std::wstring::npos;
         at = text.find(token, at + value.size()))
        text.replace(at, token.size(), value);
    return text;
}

// [CHOSEN, not recovered] The per-type part of a vehicle icon's file name: the template's retail
// ObjectTemplate.vehicleType as the engine writes it (VTHeavyTank), without "VT" and in lower case
// (heavytank). Empty for a template that is not a player control object or has no vehicle type.
std::string vehicleTypeIconSuffix(unsigned int templateId)
{
    world::IObjectTemplate* vehicle = world::objectTemplateManager->getTemplate(templateId);
    world::IPlayerControlObjectTemplate* pco = vehicle ? static_cast<world::IPlayerControlObjectTemplate*>(
        vehicle->queryInterface(world::IID_IPlayerControlObjectTemplate)) : nullptr;
    if (!pco) return std::string();
    std::ostringstream stream;
    stream << static_cast<world::VehicleType>(pco->getVehicleType());
    std::string name = stream.str();
    if (name.compare(0, 2, "VT") == 0) name.erase(0, 2);
    if (name.empty() || name == "NoVehicleType") return std::string();
    return getLowerCase(name);
}

// [CHOSEN, not recovered] True when the menu texture exists as named or as its .dds twin (the texture
// manager loads <base>.dds for a missing <base>.tga). Asked once per path.
bool menuTextureExists(const std::string& path)
{
    static std::map<std::string, bool> known;
    std::map<std::string, bool>::const_iterator it = known.find(path);
    if (it != known.end()) return it->second;
    const std::string full = "Menu/HUD/Texture/" + path;
    bool exists = io::fileManager && io::fileManager->fileExists(full);
    if (!exists) {
        const std::string::size_type dot = full.find_last_of("./\\");
        if (dot != std::string::npos && full[dot] == '.')
            exists = io::fileManager->fileExists(full.substr(0, dot) + ".dds");
    }
    known[path] = exists;
    return exists;
}

// [CHOSEN, not recovered] A vehicle icon as inline text: first <generic>_<type> (icon_vehicle_destroyed_heavytank
// beside icon_vehicle_destroyed), then the generic path itself. Empty while openbf2.hud.killfeedIcons is 0,
// no generic path is set or no texture loads.
std::wstring vehicleIconText(dice::meme::System* system, const std::string& genericPath, unsigned int templateId)
{
    if (killfeed_settings::killfeedIcons() == 0 || genericPath.empty()) return std::wstring();
    const std::string suffix = vehicleTypeIconSuffix(templateId);
    if (!suffix.empty()) {
        const std::string::size_type dot = genericPath.find_last_of("./\\");
        const std::string::size_type at = dot != std::string::npos && genericPath[dot] == '.' ? dot : genericPath.size();
        const std::string typed = genericPath.substr(0, at) + "_" + suffix + genericPath.substr(at);
        if (menuTextureExists(typed)) {
            const std::wstring icon = inlineIconText(system, typed);
            if (!icon.empty()) return icon;
        }
    }
    return inlineIconText(system, genericPath);
}

// The #VEHICLEICON# value of a destroyed vehicle: openbf2.hud.killfeed.icon.destroyedvehicle, by type first.
std::wstring vehicleIconText(dice::meme::System* system, unsigned int templateId)
{
    return vehicleIconText(system, killfeed_settings::killfeedVehicleIcon(), templateId);
}

// Fills #VEHICLEICON#; without an icon the token goes, with the one space in front of it.
std::wstring applyVehicleIcon(std::wstring text, const std::wstring& icon)
{
    if (icon.empty())
        return replaceAll(replaceAll(std::move(text), L" #VEHICLEICON#", std::wstring()), L"#VEHICLEICON#",
                          std::wstring());
    return replaceAll(std::move(text), L"#VEHICLEICON#", icon);
}

// [CHOSEN, not recovered] An optional lexicon line the player may add; when it is missing (the lexicon
// hands back the key itself) the built-in English text is used. The client never writes the lexicon.
std::wstring localizedOr(BF2HudManager* hud, const std::string& key, const wchar_t* fallback)
{
    std::wstring text = hud->getLocalizedString(key);
    return text.empty() || text == toWideString(key) ? std::wstring(fallback) : text;
}

// The three kill detail pieces, each empty when it does not apply.
//   #HEADSHOT#  the headshot icon (openbf2.hud.killfeedIcons 1|2 and the texture loads), else "HEADSHOT".
//   #VEHICLE#   optional HUD_TEXT_KILLFEED_VEHICLE_DESTROYED with #VEHICLETYPE# (default
//               "#VEHICLETYPE# DESTROYED"); #VEHICLETYPE# is the destroyed vehicle's localized HUD name.
//   #DISTANCE#  "123 m", only when the distance lies within openbf2.hud.killfeed.distance.minrange.<kind>
//               and maxrange.<kind> of the kill's one kind (killKind): judged once per kill.
struct KillTexts
{
    std::wstring headshot;
    std::wstring wallbang;   // [CHOSEN, not recovered] #WALLBANG#
    std::wstring ricochet;   // [CHOSEN, not recovered] #RICOCHET#
    std::wstring vehicleExplosion;   // [CHOSEN, not recovered] #VEHICLEEXPLOSION#
    std::wstring vehicle;
    std::wstring distance;
};

// A kill's one kind for the distance limits: a headshot first, then a destroyed vehicle, otherwise a long
// kill. Uses what happened, not what is displayed.
killfeed_settings::KillKind killKind(const KillDetail& detail)
{
    if (detail.headHit) return killfeed_settings::KILL_HEADSHOT;
    if (detail.vehicleHit) return killfeed_settings::KILL_VEHICLE;
    return killfeed_settings::KILL_LONG;
}

// True when metres lies within [minimum, maximum]; maximum 0 means no upper limit.
bool withinRange(float metres, int minimum, int maximum)
{
    return metres >= static_cast<float>(minimum) && (maximum <= 0 || metres <= static_cast<float>(maximum));
}

// [CHOSEN, not recovered] The server's kill feed policy (openbf2.sv.killfeed.*, MSG_KILLFEED_POLICY) as
// limits on the client's settings. A vanilla server sends none: the client's settings apply alone.
struct ServerKillfeedLimits
{
    bool present;
    openbf2_channel::KillfeedPolicyMessage policy;
};

ServerKillfeedLimits serverKillfeedLimits()
{
    ServerKillfeedLimits limits;
    limits.present = openbf2_channel::clientKillfeedPolicy(limits.policy);
    return limits;
}

// A piece the server shows, or hides from the public kill feed but allows on the personal lines
// ("You killed", "You were killed by") through allowpersonalkillfeed.
bool serverAllows(const ServerKillfeedLimits& limits, unsigned char showFlag, bool personal)
{
    if (!limits.present) return true;
    if (limits.policy.flags & showFlag) return true;
    return personal && (limits.policy.flags & openbf2_channel::kPolicyAllowPersonal);
}

// The pieces for one line. personal = "You killed" / "You were killed by"; otherwise the public kill feed.
// victim = the "You were killed by" line: a distance the server hides never shows there, so it cannot
// point back at the shooter (headshot and vehicle may).
// Distance limits: the higher minrange and the lower non-zero maxrange of client and server.
KillTexts buildKillTexts(BF2HudManager* hud, const KillDetail& detail, dice::meme::System* system,
                         const ServerKillfeedLimits& limits, bool personal, bool victim)
{
    KillTexts texts;
    if (detail.headshot && serverAllows(limits, openbf2_channel::kPolicyHeadshotShow, personal)) {
        const int mode = killfeed_settings::killfeedIcons();
        texts.headshot = mode == 1 || mode == 2
            ? inlineIconText(system, killfeed_settings::killfeedHeadshotIcon()) : std::wstring();
        if (texts.headshot.empty())
            texts.headshot = L"HEADSHOT";
    }
    // [CHOSEN, not recovered] #WALLBANG# / #RICOCHET#: the icon (openbf2.hud.killfeed.icon.wallbang / .ricochet) while
    // killfeedIcons is not 0 and the texture loads, else the optional lexicon line or the English word. The server
    // already left the bit out when openbf2.sv.killfeed.wallbang.show / .ricochet.show is 0.
    if (detail.wallbang) {
        if (killfeed_settings::killfeedIcons() != 0)
            texts.wallbang = inlineIconText(system, killfeed_settings::killfeedWallbangIcon());
        if (texts.wallbang.empty())
            texts.wallbang = localizedOr(hud, "HUD_TEXT_KILLFEED_WALLBANG", L"WALLBANG");
    }
    if (detail.ricochet) {
        if (killfeed_settings::killfeedIcons() != 0)
            texts.ricochet = inlineIconText(system, killfeed_settings::killfeedRicochetIcon());
        if (texts.ricochet.empty())
            texts.ricochet = localizedOr(hud, "HUD_TEXT_KILLFEED_RICOCHET", L"RICOCHET");
    }
    // [CHOSEN, not recovered] #VEHICLEEXPLOSION#: the optional lexicon line HUD_TEXT_KILLFEED_VEHICLE_EXPLOSION (default
    // "#VEHICLEICON#") with #VEHICLEICON# = openbf2.hud.killfeed.icon.vehicleexplosion, by vehicle type first, and
    // #VEHICLETYPE# = the exploding vehicle's localized HUD name. Empty after that (no icon, icons off), it reads
    // "#VEHICLETYPE# EXPLOSION". The server already sent nothing when openbf2.sv.killfeed.vehicleexplosion.show is 0.
    if (detail.vehicleExplosion) {
        const std::string nameKey = destroyedVehicleNameKey(detail.explosionTemplateId);
        const std::wstring name = nameKey.empty() ? std::wstring(L"VEHICLE") : hud->getLocalizedString(nameKey);
        const std::wstring icon = vehicleIconText(system, killfeed_settings::killfeedVehicleExplosionIcon(),
                                                  detail.explosionTemplateId);
        texts.vehicleExplosion = applyVehicleIcon(localizedOr(hud, "HUD_TEXT_KILLFEED_VEHICLE_EXPLOSION",
                                                              L"#VEHICLEICON#"), icon);
        if (texts.vehicleExplosion.find_first_not_of(L' ') == std::wstring::npos)
            texts.vehicleExplosion = L"#VEHICLETYPE# EXPLOSION";
        texts.vehicleExplosion = replaceAll(std::move(texts.vehicleExplosion), L"#VEHICLETYPE#", name);
    }
    if (detail.vehicleDestroyed && serverAllows(limits, openbf2_channel::kPolicyVehicleShow, personal)) {
        const std::string nameKey = destroyedVehicleNameKey(detail.vehicleTemplateId);
        const std::wstring name = nameKey.empty() ? std::wstring(L"VEHICLE") : hud->getLocalizedString(nameKey);
        texts.vehicle = replaceAll(applyVehicleIcon(localizedOr(hud, "HUD_TEXT_KILLFEED_VEHICLE_DESTROYED",
                                       L"#VEHICLETYPE# DESTROYED"), vehicleIconText(system, detail.vehicleTemplateId)),
                                   L"#VEHICLETYPE#", name);
    }
    const killfeed_settings::KillKind kind = killKind(detail);
    int minimum = killfeed_settings::killfeedMinRange(kind);
    int maximum = killfeed_settings::killfeedMaxRange(kind);
    if (limits.present) {
        const int serverMin = limits.policy.minRange[kind];
        const int serverMax = limits.policy.maxRange[kind];
        if (serverMin > minimum) minimum = serverMin;
        if (serverMax > 0 && (maximum <= 0 || serverMax < maximum)) maximum = serverMax;
    }
    if (detail.hasDistance && serverAllows(limits, openbf2_channel::kPolicyDistanceShow, personal && !victim)
        && withinRange(detail.metres, minimum, maximum))
        texts.distance = std::to_wstring(static_cast<unsigned int>(detail.metres)) + L" m";
    return texts;
}

// Fills #HEADSHOT#, #WALLBANG#, #RICOCHET#, #VEHICLEEXPLOSION#, #VEHICLE# and #DISTANCE# wherever the player put them in the lexicon line; a line
// without them shows no kill detail at all. An empty piece also takes the one space in front of its
// token, so "NAME #HEADSHOT# #DISTANCE#" never leaves double spaces.
std::wstring applyKillTokens(std::wstring text, const KillTexts& texts)
{
    const std::pair<const wchar_t*, const std::wstring*> pieces[6] = {
        std::make_pair(L"#HEADSHOT#", &texts.headshot),
        std::make_pair(L"#WALLBANG#", &texts.wallbang),
        std::make_pair(L"#RICOCHET#", &texts.ricochet),
        std::make_pair(L"#VEHICLEEXPLOSION#", &texts.vehicleExplosion),
        std::make_pair(L"#VEHICLE#", &texts.vehicle),
        std::make_pair(L"#DISTANCE#", &texts.distance)};
    for (const auto& piece : pieces) {
        const std::wstring token(piece.first);
        if (piece.second->empty())
            text = replaceAll(replaceAll(std::move(text), L" " + token, std::wstring()), token, std::wstring());
        else
            text = replaceAll(std::move(text), token, *piece.second);
    }
    return text;
}

// [CHOSEN, not recovered] The name of a weapon's projectile material (Shell_tank, Bullet_small_arms and so
// on); empty when the template is no fire arm or has no projectile with a known material.
std::string projectileMaterialName(world::IObjectTemplate* weapon)
{
    world::GenericFireArmTemplate* const firearm = weapon ? static_cast<world::GenericFireArmTemplate*>(
        weapon->queryImplementation(world::CID_GenericFireArmTemplate)) : nullptr;
    world::IObjectTemplate* const projectile = firearm ? firearm->getProjectileTemplate() : nullptr;
    world::SimpleObjectTemplate* const simple = projectile ? static_cast<world::SimpleObjectTemplate*>(
        projectile->queryImplementation(world::CID_SimpleObjectTemplate)) : nullptr;
    world::MaterialManager* const materials = static_cast<world::MaterialManager*>(world::materialManager);
    if (!simple || !materials) return std::string();
    world::Material* const material = materials->getMaterialById(static_cast<unsigned int>(simple->getMaterial()));
    return material ? material->getName() : std::string();
}

// [CHOSEN, not recovered] The template name of the kit a player's soldier carries; empty without one.
std::string soldierKitName(world::IPlayer* player)
{
    world::IObject* const body = player ? player->getDefaultVehicle() : nullptr;
    world::ISoldier* const soldier = body
        ? static_cast<world::ISoldier*>(body->queryInterface(world::IID_ISoldier)) : nullptr;
    world::Kit* const kit = soldier ? soldier->getKit() : nullptr;
    return kit && kit->getTemplate() ? std::string(kit->getTemplate()->getName()) : std::string();
}

// [CHOSEN, not recovered] The mod sound for one headshot: the first that exists of
// openbf2_headshot_<weapon template>, openbf2_headshot_<projectile material> and openbf2_headshot, looked up
// in lower case. For a victim whose kit openbf2.hud.killfeed.headshot.nohelmet lists, each step tries the
// name with "_nohelmet" first. Null when the mod defines none of them.
ISound* headshotModSound(world::IObjectTemplate* weapon, world::IPlayer* victim)
{
    const std::string weaponName = weapon ? std::string(weapon->getName()) : std::string();
    const std::string material = projectileMaterialName(weapon);
    const std::string kit = soldierKitName(victim);
    const bool bare = !kit.empty() && killfeed_settings::isKillfeedNoHelmetKit(kit);
    const std::string base("openbf2_headshot");
    const std::string steps[3] = {
        weaponName.empty() ? std::string() : base + "_" + getLowerCase(weaponName),
        material.empty() ? std::string() : base + "_" + getLowerCase(material),
        base};
    ISound* sound = nullptr;
    std::string chosen;
    for (const std::string& step : steps) {
        if (step.empty()) continue;
        if (bare) {
            chosen = step + "_nohelmet";
            sound = g_bfSound->getSound(chosen);
        }
        if (!sound) {
            chosen = step;
            sound = g_bfSound->getSound(chosen);
        }
        if (sound) break;
    }
    // openbf2.hud.killfeed.headshot.soundlog: the names a mod can use for this kill, and the one played.
    if (killfeed_settings::killfeedHeadshotSoundLog()) {
        const std::string line = "headshot sound: " + (sound ? chosen : std::string("built-in"))
            + " | weapon " + (weaponName.empty() ? std::string("-") : weaponName)
            + " | material " + (material.empty() ? std::string("-") : material)
            + " | victim kit " + (kit.empty() ? std::string("-") : kit)
            + (bare ? " (no helmet)" : "") + "\n";
        if (io::mainConsole) io::mainConsole->output(line);
        std::fputs(line.c_str(), stderr);
        std::fflush(stderr);
    }
    return sound;
}

// [CHOSEN, not recovered] openbf2.hud.killfeed.groupkills: a kill line waiting for the end of the frame. The
// text still holds #PLAYERCOLOR2# and #PLAYERNAME2#; kills whose text is equal (same killer, weapon and kill
// detail) add their victim to one entry and are shown as one line by BF2HudManager::flushGroupedKillLines.
struct PendingKillLine
{
    std::wstring text;
    int killerId;            // looked up at flush time; a pointer could outlive its player (disconnect, rejoin)
    int team;
    std::vector<std::pair<std::string, std::string> > victims;   // name, colour digits
};
std::vector<PendingKillLine>& pendingKillLines()
{
    static std::vector<PendingKillLine> lines;
    return lines;
}
void queueKillLine(std::wstring text, int killerId, int team, const std::string& victimName,
                   const std::string& victimColor)
{
    std::vector<PendingKillLine>& lines = pendingKillLines();
    for (PendingKillLine& line : lines)
        if (line.killerId == killerId && line.team == team && line.text == text) {
            line.victims.push_back(std::make_pair(victimName, victimColor));
            return;
        }
    PendingKillLine entry;
    entry.text = std::move(text);
    entry.killerId = killerId;
    entry.team = team;
    entry.victims.push_back(std::make_pair(victimName, victimColor));
    lines.push_back(std::move(entry));
}
// A narrow name as wide text, converted the way the kill line tokens convert it.
std::wstring wideName(BF2HudManager* hud, const std::string& name)
{
    return hud->replaceWideTokenFromString(std::wstring(L"#N#"), "#N#", std::string(name));
}

// [CHOSEN, not recovered] openbf2.hud.killfeed.headshot.soundvolume 1-100: a 2D cue for the local player's
// own headshot on an enemy (the personal #HEADSHOT#); 0 = off. A mod sound (headshotModSound,
// Common/Sound/OpenBf2_GameSounds.con) is played as defined there. Without one the cue is built like the
// 2D help voice-overs in VoiceMessages (volume group 2) from the retail hand grenade explosion.
void playKillfeedHeadshotSound(world::IObjectTemplate* weapon, world::IPlayer* victim)
{
    const int volume = killfeed_settings::killfeedHeadshotSoundVolume();
    if (!g_bfSound || volume <= 0) return;
    if (ISound* const modSound = headshotModSound(weapon, victim)) {
        modSound->play();
        return;
    }
    static const char* const path = "Common/Material/Impact/Handgranade/Handgrenade_01.wav";
    static ISound* sound = nullptr;
    static int createdVolume = -1;
    if (volume != createdVolume) {
        // Built once per volume (openbf2.hud.killfeed.headshot.soundvolume); a change rebuilds it.
        createdVolume = volume;
        if (sound) { sound->release(); sound = nullptr; }
        ISoundEngine* engine = g_bfSound->engine();
        ISoundTemplate* t = engine ? engine->createTemplate() : nullptr;
        if (t) {
            const char* names[1] = {path};
            t->setFilenames(names, 1);
            t->setVolume(static_cast<float>(volume) / 100.0f);
            t->setLoopCount(1);
            t->setIs3dSound(false);
            t->setReverbLevel(0.0f);
            t->setGlobalEffectLevel(0.0f);
            t->setStopType(0);
            t->setVolumeGroup(2);
            t->setIsUsed();
            sound = t->createSound();
            t->release();
        }
    }
    if (sound) sound->play();
}
}

// [CHOSEN, not recovered] The text of the "You destroyed ..." line.
static std::wstring youDestroyedVehicleText(BF2HudManager* hud, const KillDetail& detail, dice::meme::System* system,
                                            const ServerKillfeedLimits& limits, unsigned int templateId)
{
    const KillTexts pieces = buildKillTexts(hud, detail, system, limits, true, false);
    const std::string nameKey = destroyedVehicleNameKey(templateId);
    const std::wstring name = nameKey.empty() ? std::wstring(L"VEHICLE") : hud->getLocalizedString(nameKey);
    std::wstring text = localizedOr(hud, "HUD_CHAT_YOUDESTROYEDAVEHICLE",
                                    L"You destroyed #VEHICLETYPE# #DISTANCE#");
    text = applyKillTokens(std::move(text), pieces);
    text = applyVehicleIcon(std::move(text), vehicleIconText(system, templateId));
    text = replaceAll(std::move(text), L"#VEHICLETYPE#", name);
    return hud->replaceWideInputKeys(std::move(text));
}

// [CHOSEN, not recovered] openbf2.hud.killfeed.youdestroyedvehicle.show: a personal line for each vehicle
// the server says this player destroyed with an enemy inside (MSG_VEHICLE_DESTROYED). The server sends it
// after the kill events, so it lands below the "You killed" lines in the three-row personal list. The
// optional lexicon line HUD_CHAT_YOUDESTROYEDAVEHICLE may hold #VEHICLETYPE# and #DISTANCE#; the distance
// follows the destroyed-vehicle range and show settings of client and server.
void BF2HudManager::showDestroyedVehicleLines()
{
    openbf2_channel::VehicleDestroyed message;
    while (openbf2_channel::clientTakeVehicleDestroyed(message)) {
        world::IPlayer* local = world::playerManager->getLocalHumanPlayer();
        if (!local || local->getIsCommander() || local->getId() != message.killerPlayerId) continue;
        const ServerKillfeedLimits limits = serverKillfeedLimits();
        if (!killfeed_settings::killfeedYouDestroyedVehicle()
            || !serverAllows(limits, openbf2_channel::kPolicyVehicleShow, true))
            continue;
        const bool hasDistance = (message.flags & openbf2_channel::kVehicleDestroyedHasDistance)
            && killfeed_settings::killfeedDistance();
        // Judged as a destroyed-vehicle kill for the distance limits; no headshot or #VEHICLE# piece.
        const KillDetail detail = {false, false, hasDistance, message.metres, false, true, message.templateId};
        std::wstring text = youDestroyedVehicleText(this, detail, ref2System, limits, message.templateId);
        addServerChat(std::move(text), local->getTeam());
    }
}

// [CHOSEN, not recovered] A section-sign colour escape is a toggle (Bf2Style.cpp: highlight = !highlight):
// every "\xA7C" switches the highlight on or off, and the payload is read only when it switches on. A
// localization text that puts a colour span (say "\xA7CFFFFVodnik DESTROYED\xA71001") inside a template span that
// is already on therefore switches the template span off, and the colours of the rest of the line invert.
// This rewrites the line so the spans nest the way they read: a colour escape that opens inside an open span first
// closes the outer one; when the inner span closes, the outer colour is opened again. No colour is chosen here:
// every span keeps the payload the localization or the code gave it. A payload that is not a colour (the retail
// "1001") opens a span when none is open and closes the innermost one otherwise. "\xA7I" icons carry four
// payload characters and other escapes (\xA70-3, \xA7L) two characters; both pass through unchanged.
std::wstring nestColorSpans(const std::wstring& text)
{
    const wchar_t sign = static_cast<wchar_t>(0xA7);
    const std::wstring close = std::wstring(1, sign) + L"C1001";
    auto isColor = [](const std::wstring& payload) {
        if (payload.size() != 4 || payload == L"1001") return false;
        for (wchar_t c : payload)
            if (!((c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'F') || (c >= L'a' && c <= L'f'))) return false;
        return true;
    };
    std::vector<std::wstring> open;      // payloads of the spans that are open, outermost first
    std::wstring out;
    out.reserve(text.size() + 16);
    for (size_t i = 0; i < text.size();) {
        if (text[i] != sign || i + 1 >= text.size()) { out += text[i++]; continue; }
        const wchar_t kind = text[i + 1];
        if (kind == L'C' || kind == L'c') {
            const std::wstring payload = text.substr(i + 2, 4);
            if (payload.size() < 4) { out.append(text, i, std::wstring::npos); break; }   // cut short: leave it
            i += 6;
            if (isColor(payload)) {
                if (!open.empty()) out += close;
                open.push_back(payload);
                out += std::wstring(1, sign) + L"C" + payload;
            } else if (open.empty()) {
                open.push_back(payload);
                out += std::wstring(1, sign) + L"C" + payload;
            } else {
                open.pop_back();
                out += close;
                if (!open.empty()) out += std::wstring(1, sign) + L"C" + open.back();
            }
        } else if (kind == L'I') {
            const size_t length = std::min<size_t>(6, text.size() - i);
            out.append(text, i, length);
            i += length;
        } else {
            out.append(text, i, 2);
            i += 2;
        }
    }
    if (!open.empty()) out += close;
    return out;
}

// [CHOSEN, not recovered] openbf2.hud.killfeed.groupkills: shows the kill lines queued during this frame, one
// line per killer, weapon and kill detail. The victims follow each other separated by commas, in their own
// colours; no width limit: all of them (at most openbf2.hud.killfeed.groupkills.maxnames, default 64, the rest
// as " +n"); HudChat::wrapMessage wraps a long line onto more rows. The colour spans are nested
// by nestColorSpans, so the tail keeps the colour the localization gives it.
void BF2HudManager::flushGroupedKillLines()
{
    std::vector<PendingKillLine> lines;
    lines.swap(pendingKillLines());
    if (lines.empty()) return;
    if (!world::playerManager || !world::playerManager->getLocalHumanPlayer()) return;   // no session: drop
    // Each extra victim closes the previous name's span, writes the white ", " as its own span and opens its own
    // colour, so the toggles stay paired and every victim keeps its colour (nestColorSpans repairs the rest).
    const std::wstring separator = L"\xA7" L"C1001" L"\xA7" L"0" L"\xA7" L"CFFFF, " L"\xA7" L"C1001" L"\xA7" L"C";
    const std::wstring rest = L"\xA7" L"C1001" L"\xA7" L"0" L"\xA7" L"CFFFF +";
    const size_t limit = static_cast<size_t>(killfeed_settings::killfeedGroupKillsMaxNames());
    for (PendingKillLine& line : lines) {
        const size_t total = line.victims.size();
        auto build = [&](size_t shown) {
            std::wstring names = wideName(this, line.victims[0].first);
            for (size_t i = 1; i < shown; ++i)
                names += separator + wideName(this, line.victims[i].second) + wideName(this, line.victims[i].first);
            if (shown < total) names += rest + std::to_wstring(total - shown);
            std::wstring text = replaceWideToken(line.text, "#PLAYERCOLOR2#", wideName(this, line.victims[0].second));
            return nestColorSpans(replaceWideToken(std::move(text), "#PLAYERNAME2#", std::move(names)));
        };
        // HudChat::wrapMessage breaks a line wider than a row onto the next rows, so no width or length cut here.
        const size_t shown = total < limit ? total : limit;
        std::wstring text = build(shown);
        // A killer that left meanwhile gives a null player, which addTeamChat accepts (retail passes null too).
        world::IPlayer* const killer = world::playerManager ? world::playerManager->getPlayerFromId(line.killerId) : nullptr;
        addTeamChat(std::move(text), killer, line.team);
    }
}

// [CHOSEN, not recovered] openbf2.hud.killfeed.testlines: sample lines built with the same lexicon keys, tokens,
// icons, colours and client switches as real kills, shown only on this HUD. Nothing is sent or counted. Each
// public line names its case as the killer, so equal lines never group by accident.
static std::string firstTemplateHudName(const char* const* names, unsigned int componentId, unsigned int& templateId,
                                        world::IObjectTemplate*& found)
{
    templateId = 0;
    found = nullptr;
    for (; *names; ++names) {
        world::IObjectTemplate* const entry = world::objectTemplateManager->getTemplate(std::string(*names));
        if (!entry) continue;
        found = entry;
        templateId = entry->getId();
        auto* component = entry->queryComponent(componentId);
        if (!component) return std::string();
        return componentId == world::IID_IWeaponHudCompTemplate
            ? static_cast<world::WeaponHudCompTemplate*>(component)->getHudName()
            : static_cast<world::VehicleHudCompTemplate*>(component)->getHudName();
    }
    return std::string();
}

// [TEMP killfeed] a test line as built (public lines before the victim name is filled in); the escape sign is
// printed as '~', other non-ASCII as '?'.
static void logTestLine(int page, const std::wstring& text, const std::string& names)
{
    if (!::dice::hfe::templog::enabled()) return;
    std::string shownText;
    for (wchar_t c : text) shownText += c == 0xA7 ? '~' : (c >= 32 && c < 127 ? static_cast<char>(c) : '?');
    std::fprintf(stderr, "[TEMP killfeed] testlines page=%d victims=%s text=%s\n", page, names.c_str(),
                 shownText.c_str());
    std::fflush(stderr);
}

std::string BF2HudManager::showKillfeedTestLines(int page)
{
    world::IPlayer* const local = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    if (!local || !world::objectTemplateManager) return "testlines: join a game first";
    if (page < 1 || page > 4) return "testlines: use a page from 1 to 4";
    const int own = local->getTeam();
    const int enemy = own == 1 ? 2 : 1;
    static const char* const weaponNames[] = {"USRIF_M16A2", "RURIF_AK101", "CHRIF_TYPE95", nullptr};
    static const char* const vehicleNames[] = {"usapc_lav25", "apc_btr90", "usjep_hmmwv", "ustnk_m1a2",
                                               "rutnk_t90", "jeep_faav", nullptr};
    unsigned int weaponId = 0, vehicleId = 0;
    world::IObjectTemplate* weaponTemplate = nullptr;
    world::IObjectTemplate* vehicleTemplate = nullptr;
    const std::string weaponKey = firstTemplateHudName(weaponNames, world::IID_IWeaponHudCompTemplate,
                                                       weaponId, weaponTemplate);
    firstTemplateHudName(vehicleNames, world::IID_IVehicleHudCompTemplate, vehicleId, vehicleTemplate);
    // The vehicle explosion sample: the exploding vehicle is also its #WEAPON# (BTR-90 first).
    static const char* const explosionNames[] = {"apc_btr90", "usapc_lav25", "ustnk_m1a2", "rutnk_t90",
                                                 "usjep_hmmwv", "jeep_faav", nullptr};
    unsigned int explosionId = 0;
    world::IObjectTemplate* explosionTemplate = nullptr;
    const std::string explosionKey = firstTemplateHudName(explosionNames, world::IID_IVehicleHudCompTemplate,
                                                          explosionId, explosionTemplate);
    const std::wstring explosionWeapon = explosionKey.empty() ? std::wstring(L"BTR-90")
                                                              : getLocalizedString(explosionKey);
    std::wstring weaponText = weaponKey.empty() ? std::wstring(L"M16A2") : getLocalizedString(weaponKey);
    if (weaponTemplate && killfeed_settings::killfeedIcons() == 1) {
        auto* component = weaponTemplate->queryComponent(world::IID_IWeaponHudCompTemplate);
        const std::wstring icon = component ? inlineIconText(ref2System,
            static_cast<world::WeaponHudCompTemplate*>(component)->getAltWeaponIcon()) : std::wstring();
        if (!icon.empty()) weaponText = icon;
    }
    const ServerKillfeedLimits limits = serverKillfeedLimits();

    // A sample kill, with the client display switches applied the way readKillDetail applies them.
    auto sample = [&](bool head, float metres, bool destroyed, bool wall, bool bounce, bool explosion) {
        const KillDetail detail = {head && killfeed_settings::killfeedHeadshot(), head,
            metres > 0.0f && killfeed_settings::killfeedDistance(), metres,
            destroyed && killfeed_settings::killfeedVehicle(), destroyed, destroyed ? vehicleId : 0u,
            wall && killfeed_settings::killfeedWallbang(), bounce && killfeed_settings::killfeedRicochet(),
            explosion && killfeed_settings::killfeedVehicleExplosion(), explosion ? explosionId : 0u};
        return detail;
    };
    int queued = 0;
    std::wstring shownWeapon = weaponText;    // #WEAPON# of the next public line
    // A public kill feed line; victims = name and colour digits.
    auto publicLine = [&](const char* key, const KillDetail& detail, const std::string& killerName,
                          const std::string& killerColor, int killerTeam,
                          const std::vector<std::pair<std::string, std::string> >& victims) {
        std::wstring text = applyKillTokens(getLocalizedString(key),
                                            buildKillTexts(this, detail, ref2System, limits, false, false));
        text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME1#", std::string(killerName));
        text = replaceWideToken(std::move(text), "#WEAPON#", std::wstring(shownWeapon));
        text = replaceWideTokenFromString(std::move(text), "#PLAYERCOLOR1#", std::string(killerColor));
        --queued;                       // a killer id no player has
        std::string names;              // [TEMP killfeed]
        for (const auto& victim : victims) names += victim.first + ":" + victim.second + ";";
        logTestLine(page, text, names);
        if (killfeed_settings::killfeedGroupKills()) {
            for (const auto& victim : victims)
                queueKillLine(text, queued, killerTeam, victim.first, victim.second);
        } else {
            for (const auto& victim : victims) {
                std::wstring line = replaceWideTokenFromString(std::wstring(text), "#PLAYERNAME2#",
                                                               std::string(victim.first));
                line = replaceWideTokenFromString(std::move(line), "#PLAYERCOLOR2#", std::string(victim.second));
                addTeamChat(std::move(line), nullptr, killerTeam);
            }
        }
    };
    auto personalLine = [&](const char* key, const KillDetail& detail, bool victimLine, const char* name,
                            const std::string& color) {
        std::wstring text = applyKillTokens(getLocalizedString(key),
                                            buildKillTexts(this, detail, ref2System, limits, true, victimLine));
        text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME#", std::string(name));
        text = replaceWideTokenFromString(std::move(text), "#PLAYERCOLOR#", std::string(color));
        logTestLine(page, text, "personal");   // [TEMP killfeed]
        addServerChat(replaceWideInputKeys(std::move(text)), own);
    };
    const std::string ownColor = teamColorDigits(local, own);
    const std::string enemyColor = teamColorDigits(local, enemy);
    const std::vector<std::pair<std::string, std::string> > one(1, std::make_pair(std::string("Victim"), enemyColor));
    const char* const kills = "HUD_HUD_KILLEDBY_KILLS";

    if (page == 1) {
        publicLine(kills, sample(true, 187.0f, false, false, false, false), "Headshot", ownColor, own, one);
        publicLine(kills, sample(false, 187.0f, false, true, false, false), "Wallbang", ownColor, own, one);
        publicLine(kills, sample(false, 187.0f, false, false, true, false), "Ricochet", ownColor, own, one);
        publicLine("HUD_HUD_KILLEDBY_KILLED", sample(false, 187.0f, false, false, false, false), "NoWeapon",
                   ownColor, own, one);
    } else if (page == 2) {
        shownWeapon = explosionWeapon;
        publicLine(kills, sample(false, 187.0f, false, false, false, true), "Explosion", ownColor, own, one);
        shownWeapon = weaponText;
        publicLine(kills, sample(false, 187.0f, true, false, false, false), "VehicleDestroyed", ownColor, own, one);
        publicLine("HUD_HUD_KILLEDBY_TEAMKILLS", sample(false, 0.0f, false, false, false, false), "Teamkill",
                   ownColor, own, std::vector<std::pair<std::string, std::string> >(1,
                       std::make_pair(std::string("Friend"), ownColor)));
        std::vector<std::pair<std::string, std::string> > four;
        for (const char* name : {"Victim1", "Victim2", "Victim3", "Victim4"})
            four.push_back(std::make_pair(std::string(name), enemyColor));
        publicLine(kills, sample(false, 187.0f, false, false, false, false), "Group", ownColor, own, four);
    } else if (page == 3) {
        // Artillery: the distance follows openbf2.hud.killfeed.artillerydistance, the enemy commander's colour
        // openbf2.hud.killfeed.enemycommandercolor.
        const KillDetail artillery = sample(false, killfeed_settings::killfeedArtilleryDistance() ? 650.0f : 0.0f,
                                            false, false, false, false);
        shownWeapon = localizedOr(this, "HUD_TEXT_COMMANDER_ARTILLERY", L"Artillery");
        publicLine(kills, artillery, "EnemyCommander", commanderColorDigits(local, enemy, enemy), enemy,
                   std::vector<std::pair<std::string, std::string> >(1,
                       std::make_pair(std::string("Friend"), ownColor)));
        publicLine(kills, artillery, "OwnCommander", commanderColorDigits(local, own, own), own, one);
        std::wstring text = replaceWideInputKeys(getLocalizedString("HUD_HUD_KILLEDBY_MYSELF"));
        addTeamChat(replaceWideTokenFromString(std::move(text), "#PLAYERNAME#", std::string("Suicide")), nullptr, own);
    } else {
        personalLine("HUD_CHAT_YOUGOTAKILLSCORE", sample(true, 187.0f, false, false, false, false), false,
                     "Victim", enemyColor);
        personalLine("HUD_CHAT_YOUWEREKILLEDBY", sample(false, 187.0f, false, true, false, false), true,
                     "Killer", enemyColor);
        const KillDetail destroyed = {false, false, killfeed_settings::killfeedDistance(), 187.0f, false, true,
                                      vehicleId};
        if (killfeed_settings::killfeedYouDestroyedVehicle()) {
            std::wstring text = youDestroyedVehicleText(this, destroyed, ref2System, limits, vehicleId);
            logTestLine(page, text, "youdestroyed");   // [TEMP killfeed]
            addServerChat(std::move(text), own);
        }
    }
    flushGroupedKillLines();
    return "testlines: page " + std::to_string(page) + " of 4 shown"
        + (vehicleId ? "" : " (no known vehicle on this map: generic name and icon)");
}

std::string showKillfeedTestPage(int page)
{
    return hudManager ? hudManager->showKillfeedTestLines(page) : std::string("testlines: no HUD");
}

// [TEMP killfeed] [CHOSEN, not recovered] which icon a vehicle gets: none, the generic path or its per-type file.
static const char* loggedVehicleIcon(const std::string& genericPath, unsigned int templateId)
{
    if (!templateId || killfeed_settings::killfeedIcons() == 0 || genericPath.empty()) return "none";
    const std::string suffix = vehicleTypeIconSuffix(templateId);
    if (suffix.empty()) return "generic";
    const std::string::size_type dot = genericPath.find_last_of("./\\");
    const std::string::size_type at = dot != std::string::npos && genericPath[dot] == '.' ? dot : genericPath.size();
    return menuTextureExists(genericPath.substr(0, at) + "_" + suffix + genericPath.substr(at)) ? "per-type"
                                                                                               : "generic";
}

// [TEMP killfeed] [CHOSEN, not recovered] one line per kill event: who, the distance and whether it shows, the
// display switches, the kill marks and the vehicles. Obeys openbf2.debug.log.
static void logKillEvent(const KillDetail& detail, world::IPlayer* killer, world::IPlayer* victim)
{
    if (!::dice::hfe::templog::enabled()) return;
    char clock[16] = "-";
    const std::time_t now = std::time(nullptr);
    if (const std::tm* const local = std::localtime(&now))
        std::strftime(clock, sizeof(clock), "%H:%M:%S", local);
    auto templateName = [](unsigned int templateId) {
        world::IObjectTemplate* const entry =
            templateId ? world::objectTemplateManager->getTemplate(templateId) : nullptr;
        return entry ? std::string(entry->getName()) : std::string("-");
    };
    const unsigned int destroyedId = detail.vehicleHit ? detail.vehicleTemplateId : 0u;
    const unsigned int explosionId = detail.explosionTemplateId;
    const std::string destroyedType = destroyedId ? vehicleTypeIconSuffix(destroyedId) : std::string();
    const std::string explosionType = explosionId ? vehicleTypeIconSuffix(explosionId) : std::string();
    if (!::dice::hfe::templog::enabled())
        return;   // global test-log switch (BF2_LOG_ALL / openbf2.debug.log), default off
    std::fprintf(stderr,
        "[TEMP killfeed] killevent time=%s killer=\"%s\" victim=\"%s\" commander=%d metres=%.1f shown=%d"
        " distance=%d artillerydistance=%d enemycommandercolor=%d icons=%d wallbangshow=%d ricochetshow=%d"
        " explosionshow=%d headshot=%d wallbang=%d ricochet=%d explosionkill=%d"
        " destroyed=%s destroyedtype=%s destroyedicon=%s explosion=%s explosiontype=%s explosionicon=%s\n",
        clock, killer ? killer->getName().c_str() : "-", victim ? victim->getName().c_str() : "-",
        killer && killer->getIsCommander() ? 1 : 0, static_cast<double>(detail.metres), detail.hasDistance ? 1 : 0,
        killfeed_settings::killfeedDistance() ? 1 : 0, killfeed_settings::killfeedArtilleryDistance() ? 1 : 0,
        killfeed_settings::killfeedEnemyCommanderColor() ? 1 : 0, killfeed_settings::killfeedIcons(),
        killfeed_settings::killfeedWallbang() ? 1 : 0, killfeed_settings::killfeedRicochet() ? 1 : 0,
        killfeed_settings::killfeedVehicleExplosion() ? 1 : 0, detail.headHit ? 1 : 0, detail.wallbang ? 1 : 0,
        detail.ricochet ? 1 : 0, detail.vehicleExplosion ? 1 : 0,
        templateName(destroyedId).c_str(), destroyedType.empty() ? "-" : destroyedType.c_str(),
        loggedVehicleIcon(killfeed_settings::killfeedVehicleIcon(), destroyedId),
        templateName(explosionId).c_str(), explosionType.empty() ? "-" : explosionType.c_str(),
        loggedVehicleIcon(killfeed_settings::killfeedVehicleExplosionIcon(), explosionId));
    std::fflush(stderr);
}

// BF2.exe 0x00753DE0
void BF2HudManager::handleGameLogicEvent(unsigned int id, EventNode*, void* data)
{
    using namespace world;
    switch (id) {
    case 8: {
        IPlayer* local = playerManager->getLocalHumanPlayer();
        if (!data || !local) return;
        const int localId = local->getId();
        if (localId != eventValue<int>(data)) return;
        const int pending = m_field11c->m_pendingTeam;
        const int team = eventValue<int>(data, 4);
        if (gameLogic && gameLogic->getGameStatus() == 1 && local->getIsAlive())
            m_field11c->m_field005 = true;
        const int displayed = team == -1 ? local->getTeam() : team;
        m_field11c->setDisplayedTeam(displayed);
        if (pending == -1) return;
        if (team == -1) {
            m_field11c->m_teamChangePending = false;
            return;
        }
        auto text = getLocalizedString(pending != team ? "HUD_HUD_MENU_TEAMS_EQUALIZE" : "HUD_TEXT_MENU_CHANGED_TEAM");
        text = replaceWideInputKeys(std::move(text));
        static_cast<HudInformationLayer*>(g_hudInformationLayer)->setDeathMessage(std::move(text));
        if (pending == team) {
            m_field11c->m_pendingTeam = team;
            m_field11c->suicide();
        }
        if (gameLogic) {
            const char* name = gameLogic->getTeamName(eventValue<int>(data, 4)).c_str();
            g_bfSound->playSound(formatString("%s_TeamSelect", name));
        }
        if (pending != team) {
            if (getMode() == 1) setDone(true);
        } else if (getMode() != 1) {
            setMode(1, true);
            m_field11c->setDisplayedTeam(team);
        }
        if (m_field100) m_field100->clear();
        refreshChatCategory(8);
        return;
    }
    case 14: {
        IPlayer* local = playerManager->getLocalHumanPlayer();
        IObject* object = io::networkManager->getObject(eventValue<unsigned short>(data));
        if (object && local && local->getDefaultVehicle() == object && getMode() == 1)
            setMode(0, true);
        // Retail falls through into kill-feed processing. ArmorGLComp posts only
        // two bytes here; the following larger payload reads are a shipped defect.
    }
    case 3: {
        IPlayer* local = playerManager->getLocalHumanPlayer();
        if (!data) return;
        // [CHOSEN, not recovered] See readKillDetail; event 14 falls through here with two bytes.
        KillDetail detail = {false, false, false, 0.0f, false, false, 0u};
        if (id == 3) detail = readKillDetail(data);
        const ServerKillfeedLimits limits = serverKillfeedLimits();
        const KillTexts killTexts = buildKillTexts(this, detail, ref2System, limits, false, false);     // kill feed
        const KillTexts personalTexts = buildKillTexts(this, detail, ref2System, limits, true, false); // You killed
        const KillTexts victimTexts = buildKillTexts(this, detail, ref2System, limits, true, true);    // You were killed by
        std::string weaponName;
        IPlayer* victim = playerManager->getPlayerFromId(eventValue<unsigned char>(data, 1));
        IPlayer* killer = eventValue<unsigned char>(data, 2)
            ? playerManager->getPlayerFromId(eventValue<unsigned char>(data)) : nullptr;
        if (id == 3) logKillEvent(detail, killer, victim);   // [TEMP killfeed]
        bool localKill = false;
        if (local && victim && !local->getIsCommander()) {
            const int localId = local->getId();
            localKill = localId == eventValue<unsigned char>(data) && eventValue<unsigned char>(data, 2);
        }
        if (localKill) {
            const int victimTeam = victim->getTeam();
            if (victimTeam != local->getTeam()) {
                const char* name = victim->getName().c_str();
                const int team = local->getTeam();
                std::string copiedName(name);
                auto text = getLocalizedString("HUD_CHAT_YOUGOTAKILLSCORE");
                // [CHOSEN, not recovered] #HEADSHOT# / #VEHICLE# / #DISTANCE# where the lexicon line has them.
                text = applyKillTokens(std::move(text), personalTexts);
                text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME#", std::move(copiedName));
                text = replaceWideTokenFromString(std::move(text), "#PLAYERCOLOR#",
                                                  playerColorDigits(local, victim, victimTeam));
                text = replaceWideInputKeys(std::move(text));
                addServerChat(std::move(text), team);
            }
        }
        if (killer) {
            bool missingWeapon = false;
            if (victim) {
                const int victimId = victim->getId();
                if (victimId == killer->getId()) {
                    const int idAgain = victim->getId();
                    IPlayer* resolved = playerManager->getPlayerFromId(idAgain);
                    if (resolved) {
                        const char* name = resolved->getName().c_str();
                        const int team = resolved->getTeam();
                        std::string copiedName(name);
                        auto text = getLocalizedString("HUD_HUD_KILLEDBY_MYSELF");
                        text = replaceWideInputKeys(std::move(text));
                        text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME#", std::move(copiedName));
                        addTeamChat(std::move(text), nullptr, team);
                    }
                    return;
                }
            }
            bool localVictim = false;
            if (local) {
                const int localId = local->getId();
                localVictim = localId == eventValue<unsigned char>(data, 1);
            }
            if (localVictim) {
                auto text = getLocalizedString("HUD_TEXT_MENU_YOU_WERE_KILLED");
                text = replaceWideInputKeys(std::move(text));
                static_cast<HudInformationLayer*>(g_hudInformationLayer)->setDeathMessage(std::move(text));
                const char* name = killer->getName().c_str();
                const int team = local->getTeam();
                std::string copiedName(name);
                text = getLocalizedString("HUD_CHAT_YOUWEREKILLEDBY");
                // [CHOSEN, not recovered] the same tokens as "You killed" (applyKillTokens).
                text = applyKillTokens(std::move(text), victimTexts);
                text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME#", std::move(copiedName));
                text = replaceWideTokenFromString(std::move(text), "#PLAYERCOLOR#",
                                                  playerColorDigits(local, killer, killer->getTeam()));
                text = replaceWideInputKeys(std::move(text));
                addServerChat(std::move(text), team);
            }
            IObjectTemplate* vehicleTemplate = objectTemplateManager->getTemplate(eventValue<unsigned int>(data, 8));
            IObjectTemplate* weaponTemplate = nullptr;
            if (vehicleTemplate) {
                weaponTemplate = objectTemplateManager->getTemplate(eventValue<unsigned int>(data, 12));
                if (weaponTemplate) {
                    weaponTemplate->queryImplementation(CID_GenericFireArmTemplate);
                    if (vehicleTemplate->getClassID() == CID_SoldierTemplate ||
                        vehicleTemplate->getClassID() == CID_LadderContainerTemplate ||
                        vehicleTemplate->getClassID() == CID_ParachuteTemplate) {
                        auto* component = weaponTemplate->queryComponent(IID_IWeaponHudCompTemplate);
                        if (component) weaponName = static_cast<WeaponHudCompTemplate*>(component)->getHudName();
                        else missingWeapon = true;
                    }
                }
                if (weaponName.empty() && !missingWeapon) {
                    auto* component = vehicleTemplate->queryComponent(IID_IVehicleHudCompTemplate);
                    if (component) weaponName = static_cast<VehicleHudCompTemplate*>(component)->getHudName();
                    else if (weaponTemplate) {
                        component = weaponTemplate->queryComponent(IID_IWeaponHudCompTemplate);
                        if (component) weaponName = static_cast<WeaponHudCompTemplate*>(component)->getHudName();
                    }
                }
            }
            if (weaponName.empty() && !vehicleTemplate && killer->getVehicle() && killer->getVehicle()->getTemplate()) {
                // The object exposes a const template, but retail dispatches
                // the template's non-const component query on this path.
                auto* component = const_cast<IObjectTemplate*>(killer->getVehicle()->getTemplate())->queryComponent(IID_IVehicleHudCompTemplate);
                if (component) weaponName = static_cast<VehicleHudCompTemplate*>(component)->getHudName();
            }
            if (!victim) return;
            const int victimTeam = victim->getTeam();
            const char* key = victimTeam != killer->getTeam()
                ? (!weaponName.empty() && !missingWeapon ? "HUD_HUD_KILLEDBY_KILLS" : "HUD_HUD_KILLEDBY_KILLED")
                : "HUD_HUD_KILLEDBY_TEAMKILLS";
            const char* victimName = victim->getName().c_str();
            const char* killerName = killer->getName().c_str();
            const int team = killer->getTeam();
            std::string copiedVictimName(victimName);
            auto weaponText = getLocalizedString(weaponName);
            // [CHOSEN, not recovered] #HEADSHOT# / #VEHICLE# / #DISTANCE# go only where the lexicon line
            // has them; nothing is added otherwise. openbf2.hud.killfeedIcons 1 also swaps a hand weapon's name
            // for its small HUD icon (text stays when the icon is missing); vehicle kills keep the name.
            auto text = getLocalizedString(key);
            text = applyKillTokens(std::move(text), killTexts);
            if (!weaponName.empty() && !missingWeapon) {
                const bool onFoot = vehicleTemplate &&
                    (vehicleTemplate->getClassID() == CID_SoldierTemplate ||
                     vehicleTemplate->getClassID() == CID_LadderContainerTemplate ||
                     vehicleTemplate->getClassID() == CID_ParachuteTemplate);
                if (id == 3 && onFoot && weaponTemplate && killfeed_settings::killfeedIcons() == 1) {
                    auto* component = weaponTemplate->queryComponent(IID_IWeaponHudCompTemplate);
                    const std::wstring icon = component ? inlineIconText(ref2System,
                        static_cast<WeaponHudCompTemplate*>(component)->getAltWeaponIcon()) : std::wstring();
                    if (!icon.empty()) weaponText = icon;
                }
                // The local player's own headshot on an enemy (every client sees every kill line).
                if (!personalTexts.headshot.empty() && local && local->getId() == killer->getId()
                    && victim->getTeam() != local->getTeam())
                    playKillfeedHeadshotSound(weaponTemplate, victim);
            }
            std::string copiedKillerName(killerName);
            text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME1#", std::move(copiedKillerName));
            text = replaceWideToken(std::move(text), "#WEAPON#", std::move(weaponText));
            text = replaceWideTokenFromString(std::move(text), "#PLAYERCOLOR1#",
                                              playerColorDigits(local, killer, team));
            if (id == 3 && killfeed_settings::killfeedGroupKills()) {
                // [CHOSEN, not recovered] shown at the end of the frame, see flushGroupedKillLines.
                queueKillLine(std::move(text), killer->getId(), team, copiedVictimName,
                              playerColorDigits(local, victim, victimTeam));
            } else {
                text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME2#", std::move(copiedVictimName));
                text = replaceWideTokenFromString(std::move(text), "#PLAYERCOLOR2#",
                                                  playerColorDigits(local, victim, victimTeam));
                addTeamChat(std::move(text), killer, team);
            }
        } else {
            if (!victim) return;
            weaponName = "HUD_TEXT_COMMANDER_ARTILLERY";
            const unsigned char code = eventValue<unsigned char>(data);
            if (code == 0xFD || code == 0xFE) {
                int team;
                const char* name;
                if (code == 0xFD) {
                    team = victim->getTeam() == 1 ? 2 : 1;
                    name = victim->getName().c_str();
                } else {
                    name = victim->getName().c_str();
                    team = victim->getTeam();
                }
                std::string copiedName(name);
                auto weaponText = getLocalizedString(weaponName);
                std::string killerName(" ");
                auto text = getLocalizedString(code == 0xFD ? "HUD_HUD_KILLEDBY_KILLS" : "HUD_HUD_KILLEDBY_TEAMKILLS");
                text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME1#", std::move(killerName));
                text = replaceWideToken(std::move(text), "#WEAPON#", std::move(weaponText));
                text = replaceWideTokenFromString(std::move(text), "#PLAYERNAME2#", std::move(copiedName));
                text = replaceWideTokenFromString(std::move(text), "#PLAYERCOLOR1#",
                                                  teamColorDigits(local, team));
                text = replaceWideTokenFromString(std::move(text), "#PLAYERCOLOR2#",
                                                  playerColorDigits(local, victim, victim->getTeam()));
                addTeamChat(std::move(text), victim, team);
            }
        }
        m_field2ec = victim->getId();
        return;
    }
    case 9: case 10: case 11: case 12: {
        IPlayer* local = playerManager->getLocalHumanPlayer();
        if (!local || (id != 11 && local->getIsCommander())) return;
        const int subtype = eventValue<int>(data);
        const char* key = nullptr;
        if (id == 9) {
            switch (subtype) {
            case 0: return;
            case 1: key = "HUD_HUD_ASSIST_KILL_TARGETING"; break;
            case 2: key = "HUD_HUD_ASSIST_KILL_KILL_DAMAGE"; break;
            case 3: key = "HUD_HUD_ASSIST_KILL_DRIVER_PASSENGER"; break;
            default: Debug(DEBUGTYPE_6, hudSource, 0x151A, "") << "Unknown Assist-type " << subtype; return;
            }
        } else if (id == 11) {
            const int targetId = eventValue<int>(data, 4);
            const int third = eventValue<int>(data, 8);
            if (targetId == local->getId()) {
                const std::string message("AUTO_MOODGP_friendlyfire");
                game->radioMessage(static_cast<TargetChannel>(14), message, local, third, true, true);
                return;
            }
            switch (subtype) {
            case 0: key = "HUD_HUD_TEAM_DAMAGE_PLAYER"; break;
            case 1: key = "HUD_HUD_TEAM_DAMAGE_VEHICLE"; break;
            default: Debug(DEBUGTYPE_6, hudSource, 0x152E, "") << "Unknown Teamdamage-type " << subtype; return;
            }
        } else if (id == 12) {
            switch (subtype) {
            case 0: key = "HUD_HUD_CONQUEST_FULL_CAPTURE"; break;
            case 1: key = "HUD_HUD_CONQUEST_DEFENDED_FLAG"; break;
            case 2: key = "HUD_HUD_CONQUEST_CAPTURE_ASSIST"; break;
            case 3: key = "HUD_HUD_CONQUEST_NEUTRALIZE"; break;
            case 4: key = "HUD_HUD_CONQUEST_NEUTRALIZE_ASSIST"; break;
            default: Debug(DEBUGTYPE_6, hudSource, 0x1548, "") << "Unknown Conquest-type " << subtype; return;
            }
        } else {
            switch (subtype) {
            case 0: key = "HUD_HUD_REPLENISH_GOT_HEALING_POINT"; break;
            case 1: key = "HUD_HUD_REPLENISH_GOT_REPAIR_POINT"; break;
            case 2: key = "HUD_HUD_REPLENISH_GOT_AMMO_POINT"; break;
            case 3: key = "HUD_HUD_REPLENISH_DRIVER"; break;
            case 4: key = "HUD_HUD_REPLENISH_REVIVE_SCORE"; break;
            case 5: key = "HUD_HUD_DESTROY_STRATEGIC"; break;
            default: Debug(DEBUGTYPE_6, hudSource, 0x1564, "") << "Unknown Replenish-type " << subtype; return;
            }
        }
        const int team = local->getTeam();
        auto text = getLocalizedString(key);
        text = replaceWideInputKeys(std::move(text));
        addServerChat(std::move(text), team);
        return;
    }
    case 4: {
        IPlayer* local = playerManager->getLocalHumanPlayer();
        const int team = eventValue<int>(data);
        if (local && local->getTeam() == team) g_bfSound->playSound(std::string("tickets_low"));
        return;
    }
    case 1: {
        const int status = eventValue<int>(data);
        if (status == 4) {
            showConnectionMessage(getLocalizedString("GAME_MESSAGE_GAME_PAUSED"));
            if (isCommanderShown()) setMode(15, true);
            setMode(0, true);
        } else if (status == 2) {
            IPlayer* local = playerManager->getLocalHumanPlayer();
            if (local) {
                if (isCommanderShown()) setMode(15, true);
                setMode(11, true);
                if (gameLogic) gameLogic->selectSpawnGroup(local, 0);
                local->enableVOHelp(false);
                playRoundResultSound();
            }
        } else if (status == 1) {
            if (m_field324 != 4) {
                resetHudState();
                IPlayer* local = playerManager->getLocalHumanPlayer();
                if (!local || !local->getIsAlive()) setMode(1, true);
            }
            clearConnectionMessage();
        }
        m_field324 = status;
        return;
    }
    default: return;
    }
}
} } }
#endif
