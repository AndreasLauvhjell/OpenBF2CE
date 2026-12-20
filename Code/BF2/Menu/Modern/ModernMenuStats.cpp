// [CHOSEN, not recovered] Modern menu: the data of the four BFHQ pages (statistics, leaderboards and
// awards), read through the same host interfaces and in the same order as the Flash pages
// (SwiffPlayer.cpp, the bfhq lists).
#include "../../Core/BuildConfig.h"
#if !DEDICATED && defined(BF2_MODERN_MENU)

#include "ModernMenuData.h"

#include "../ISwiffHost.h"
#include "../../Core/ClassManager.h"
#include "../../Core/SmartItf.h"               // classManager
#include "../../Game/IModInfo.h"
#include "../../Game/ProfileManager.h"
#include "../../Game/Persistence/PlayerAwards.h"
#include "../../Game/Persistence/SearchForPlayer.h"

#include <cstdio>
#include <ctime>
#include <memory>

namespace dice { namespace hfe { namespace modern { namespace data {
namespace {

#define MENU_IMAGES "game:Menu/External/FlashMenu/images/"

// The orders and keys of the retail statistics lists.
const char* const kWeaponKeys[13] = {
    "BFHQ_assaultrifles", "BFHQ_grenadelauncher", "BFHQ_carbines", "BFHQ_lightmachineguns", "BFHQ_sniperrifles",
    "BFHQ_pistols", "BFHQ_ataa", "BFHQ_submachineguns", "BFHQ_shotguns", "BFHQ_knife", "BFHQ_defibrillator",
    "BFHQ_explosives", "BFHQ_handgrenade" };
const char* const kVehicleKeys[7] = {
    "BFHQ_armor", "BFHQ_aviator", "BFHQ_airdefence", "BFHQ_helicopter", "BFHQ_transport", "BFHQ_artillery",
    "BFHQ_grounddefense" };
const char* const kKitKeys[7] = {
    "BFHQ_antitank", "BFHQ_assault", "BFHQ_engineer", "BFHQ_medic", "BFHQ_specops", "BFHQ_support", "BFHQ_sniper" };
const char* const kScoreKeys[5] = {
    "BFHQ_lb_overall", "BFHQ_lb_risingstar", "BFHQ_lb_commander", "BFHQ_lb_teamwork", "BFHQ_lb_combatc" };
const char* const kArmies[10] = {
    "US", "MEC", "CH", "SEALS", "SAS", "SPETZ", "MECSF", "CHINSURGENT", "MEINSURGENT", "EU" };

ui::ISwiffHost* host()
{
    return static_cast<ui::ISwiffHost*>(classManager->getSingleton(std::string("SwiffHost")));
}

// The plain part of a key ("BFHQ_armor" -> "armor") when the game has no text for it.
std::string word(const char* key)
{
    const std::string text = key;
    return localised(text, text.substr(text.find_last_of('_') + 1));
}

std::string number(int value) { return std::to_string(value); }

std::string rankName(ui::ISwiffHost* h, int rank)
{
    const std::string key = h->getRankName(rank);
    return localised(key, key);
}

std::string rankImage(int rank)
{
    return MENU_IMAGES "ranks/front/rank_" + std::to_string(rank) + ".png";
}

int ownProfile()
{
    IProfileManager* online = static_cast<IProfileManager*>(classManager->getSingleton(std::string("ProfileManager")));
    int id = 0;
    if (!online || !online->isLoggedIn() || !online->getProfileId(id))
        return 0;
    return id;
}

// The player the pages show: pid, or the own account for 0.
int shownProfile(int pid, std::string& reason)
{
    const int own = ownProfile();
    if (!own)
    {
        reason = "Statistics need a logged in online account.";
        return 0;
    }
    return pid ? pid : own;
}

std::string favouriteName(const char* const* keys, int count, int index)
{
    return index >= 0 && index < count ? word(keys[index]) : std::string("-");
}

std::string favouriteImage(const char* kind, int index)
{
    return index >= 0 ? MENU_IMAGES "favorite/" + std::string(kind) + "_" + std::to_string(index) + ".png" : std::string();
}

const IModInfo::Map* mapOf(int gameSpyId)
{
    IModInfo* mods = static_cast<IModInfo*>(classManager->getSingleton(std::string("ModInfo")));
    return mods ? mods->getMapFromGameSpyId(gameSpyId) : 0;
}

std::string mapImage(const IModInfo::Map* map)
{
    return map ? "game:Levels/" + std::string(map->path.c_str()) + "/Info/favoriteMap.png" : std::string();
}

std::string mapName(const IModInfo::Map* map)
{
    return map ? localised(map->name.c_str(), map->name.c_str()) : std::string("-");
}

} // namespace

bool searchPlayers(const std::string& name, std::vector<modernmenu::ListItem>& out, std::string& reason)
{
    ui::ISwiffHost* h = host();
    ISearchForPlayer* search = h ? static_cast<ISearchForPlayer*>(h->getSearchForPlayer()) : 0;
    std::vector<ISearchForPlayer::Player> rows;
    // As the Flash menu's "Profile.searchPlayer": any match, and the answer before the call returns.
    if (!search || !search->search(name, false, false) || !search->getPlayers(rows))
    {
        reason = "The statistics server did not answer.";
        return false;
    }
    for (const ISearchForPlayer::Player& player : rows)
    {
        modernmenu::ListItem item;
        item.id = player.profileId;
        item.columns = { player.nick };
        out.push_back(item);
    }
    return true;
}

bool playerStats(int pid, modernmenu::StatTable& out, std::string& reason)
{
    const int profile = shownProfile(pid, reason);
    ui::ISwiffHost* h = host();
    if (!profile || !h)
        return false;
    const std::unique_ptr<SwiffPlayerStatsRecord> record(new SwiffPlayerStatsRecord());
    if (!h->getPlayerStatsRecord(profile, *record))
    {
        reason = "The statistics server did not answer.";
        return false;
    }
    const SwiffPlayerStatsRecord& r = *record;
    out.nick = r.nick;
    out.rankName = rankName(h, r.rank);
    out.rankImage = rankImage(r.rank);
    out.nextRankName = rankName(h, r.rank + 1);
    out.nextRankImage = rankImage(r.rank + 1);
    // The host computes the progress for its selected player only.
    const int selected = h->getSelectedPlayerId();
    h->setSelectedPlayerId(profile);
    out.rankProgress = h->getRankProgress();
    h->setSelectedPlayerId(selected);

    out.personal = {
        { word("BFHQ_globalscore"), number(r.scor) }, { "Enlisted", r.jond }, { "Last Battle", r.lbtl },
        { word("BFHQ_timeascommander"), r.tcdr }, { "Squad Leader", r.tsql }, { "Squad Member", r.tsqm },
        { "Lone Wolf", r.tlwf },
    };
    out.globals = {
        { "Global score", number(r.scor) }, { "Wins", number(r.wins) }, { "Losses", number(r.loss) },
        { "Teamwork score", number(r.twsc) }, { "Combat score", number(r.cmsc) },
        { "Commander score", number(r.cdsc) },
    };
    out.teamwork = {
        { "Teamwork score", number(r.twsc) }, { "Captured CP", number(r.cpcp) },
        { "Capture Assist", number(r.cacp) }, { "Defended CP", number(r.dfcp) },
        { "Kill assists", number(r.kila) }, { "Heal", number(r.heal) }, { "Revive", number(r.rviv) },
        { "Support", number(r.rsup) }, { "Repair", number(r.rpar) }, { "Driver score", number(r.dkas_dsab) },
    };
    out.combat = {
        { "Combat score", number(r.cmsc) }, { "Kills", number(r.kill) }, { "Deaths", number(r.deth) },
        { "Score per minute", r.ospm }, { "Kills per minute", r.klpm }, { "Deaths per minute", r.dtpm },
        { "Kills per round", r.klpr }, { "Deaths per round", r.dtpr }, { "Kill streak", number(r.bksk) },
        { "Death streak", number(r.wdsk) },
    };
    const auto name = [](const std::string& nick) { return nick.empty() || nick == " " ? std::string("-") : nick; };
    out.opponent = name(r.vmns);
    out.opponentRank = out.opponent == "-" ? std::string() : rankImage(r.vmrs);
    out.opponentKills = r.vmks;
    out.victim = name(r.mvns);
    out.victimRank = out.victim == "-" ? std::string() : rankImage(r.mvrs);
    out.victimKills = r.mvks;

    const IModInfo::Map* favourite = r.fmap >= 0 ? mapOf(r.fmap) : 0;
    out.tiles = {
        { "KITS", favouriteName(kKitKeys, 7, r.fkit), favouriteImage("kit", r.fkit), r.fkitTime },
        { "VEHICLE CATEGORY", favouriteName(kVehicleKeys, 7, r.fveh), favouriteImage("vehicles", r.fveh), r.fvehTime },
        { "WEAPON", favouriteName(kWeaponKeys, 13, r.fwea), favouriteImage("weapon", r.fwea), r.fweaTime },
        { "MAP", mapName(favourite), mapImage(favourite), r.fmapTime },
    };
    for (int i = 0; i < 10; ++i)
    {
        const SwiffPlayerStatsArmy& army = r.armies[i];
        if (i >= 3 && i != 9 && !army.wins && !army.losses)
            continue;                                  // the expansion armies but EU, when never played
        out.armies.push_back({ MENU_IMAGES "bigflag_" + std::string(kArmies[i]) + ".png",
                               { localised("ARMY_" + std::string(kArmies[i]), kArmies[i]), army.time,
                                 number(army.wins), number(army.losses) } });
    }
    for (const SwiffPlayerStatsMapRow& row : r.maps)
    {
        const IModInfo::Map* map = mapOf(row.id);
        if (map)
            out.maps.push_back({ mapImage(map), { mapName(map), row.time, number(row.wins), number(row.losses) } });
    }
    for (int i = 0; i < 13; ++i)
    {
        const SwiffPlayerStatsWeapon& weapon = r.weapons[i];
        out.weapons.push_back({ std::string(), { word(kWeaponKeys[i]), number(weapon.kills), number(weapon.deaths),
                                                 number(weapon.accuracy) + "%", weapon.kd, weapon.time } });
    }
    for (int i = 0; i < 7; ++i)
    {
        if (i == 5)
            continue;                                  // the retail list leaves artillery out
        const SwiffPlayerStatsVehicle& vehicle = r.vehicles[i];
        out.vehicles.push_back({ std::string(), { word(kVehicleKeys[i]), number(vehicle.kills),
                                                  number(vehicle.roadKills), number(vehicle.deaths), vehicle.kd,
                                                  vehicle.time } });
    }
    for (int i = 0; i < 7; ++i)
    {
        const SwiffPlayerStatsKit& kit = r.kits[i];
        out.kits.push_back({ std::string(), { word(kKitKeys[i]), number(kit.kills), number(kit.deaths), kit.kd,
                                              kit.time } });
    }
    out.accuracy = number(r.osaa) + "%";
    return true;
}

// Categories in the order of the retail drop-down: scores, kits, vehicles, kit equipment.
namespace {

// The request numbers of the retail host.
int boardRequest(int category, int board)
{
    if (category == 1)
        return 5 + board;
    if (category == 2)
        return 12 + board;
    if (category == 3)
        return 19 + board;
    return board;
}

// Up to twenty places out of the storage of one board.
void readBoard(ui::ISwiffHost* h, const SwiffLeaderboardCache* cache, int category, int board, modernmenu::BoardPage& out)
{
    const auto add = [&out](int n, int pid, const std::string& nick, int rank, const std::string& country,
                            std::vector<std::string> values) {
        modernmenu::BoardRow row;
        row.position = n;
        row.pid = pid;
        row.nick = nick;
        row.rank = rankImage(rank);
        row.flag = MENU_IMAGES "Flags/" + country + ".png";
        row.values = std::move(values);
        out.rows.push_back(row);
    };
    const auto take = [&](const auto& group, const auto& cells) {
        out.total = group.numPlayers;
        out.updated = group.updated;
        for (const auto& entry : group.rows)
        {
            if (out.rows.size() >= 20)
                break;
            add(entry.n, entry.pid, entry.nick, entry.playerRank, entry.countryCode, cells(entry));
        }
    };
    const auto score = [](const SwiffLeaderboardScoreRow& e) { return std::vector<std::string>{ number(e.values[0]) }; };
    const auto kills = [h](const SwiffLeaderboardRow& e) {
        return std::vector<std::string>{ number(e.values[0]), number(e.values[1]), h->formatDuration(e.values[2]) };
    };
    if (category == 0)
    {
        out.headers = { "SCORE" };
        if (board == 1)
            take(cache->risingStar, [](const SwiffLeaderboardRisingStarRow& e) {
                return std::vector<std::string>{ e.weeklyScore };
            });
        else if (board == 4)
        {
            take(cache->combat, [](const SwiffLeaderboardRow& e) {
                return std::vector<std::string>{ number(e.values[0]) };
            });
        }
        else
            take(board == 0 ? cache->overall : board == 2 ? cache->commander : cache->teamwork, score);
    }
    else if (category == 1 && board < 7)
    {
        out.headers = { "KILLS", "DEATHS", "TIME" };
        take(cache->kits[board], kills);
    }
    else if (category == 2 && board < 7)
    {
        out.headers = { "KILLS", "DEATHS", "TIME" };
        take(cache->vehicles[board], kills);
    }
    else if (category == 3 && board < 12)
    {
        out.headers = { "KILLS", "DEATHS", "TIME", "ACCURACY" };
        take(cache->weapons[board], [h](const SwiffLeaderboardWeaponRow& e) {
            return std::vector<std::string>{ number(e.values[0]), number(e.values[1]), h->formatDuration(e.values[2]),
                                             number(e.values[3]) };
        });
    }
}

} // namespace

std::vector<modernmenu::BoardCategory> leaderboardCategories()
{
    std::vector<modernmenu::BoardCategory> result(4);
    const auto fill = [](modernmenu::BoardCategory& category, const char* key, const char* fallback,
                         const char* const* keys, int count, int skip) {
        category.name = localised(key, fallback);
        for (int i = 0; i < count; ++i)
        {
            if (i == skip)
                continue;
            modernmenu::BoardInfo board;
            board.id = i;
            board.name = word(keys[i]);
            board.description = localised(std::string(keys[i]) + "_desc", std::string());
            category.boards.push_back(board);
        }
    };
    fill(result[0], "BFHQ_leaderboardscores", "Scores", kScoreKeys, 5, -1);
    fill(result[1], "BFHQ_leaderboardkits", "Kits", kKitKeys, 7, -1);
    fill(result[2], "BFHQ_leaderboardvehicles", "Vehicles", kVehicleKeys, 7, 5);
    fill(result[3], "BFHQ_leaderboardinfantryequipment", "Kit equipment", kWeaponKeys, 9, -1);
    return result;
}

bool leaderboardPlace(int category, int board, int pid, modernmenu::BoardRow& out);

bool leaderboard(int category, int board, int position, modernmenu::BoardPage& out, std::string& reason)
{
    ui::ISwiffHost* h = host();
    if (!h || category < 0 || category > 3 || board < 0)
        return false;
    const std::unique_ptr<SwiffLeaderboardCache> cache(new SwiffLeaderboardCache());
    h->getLeaderboard(cache.get(), boardRequest(category, board), position);
    readBoard(h, cache.get(), category, board, out);

    // The own place on this board.
    out.ownPid = ownProfile();
    modernmenu::BoardRow own;
    if (out.ownPid && leaderboardPlace(category, board, 0, own))
        out.ownPosition = own.position;
    if (out.rows.empty())
        reason = "The statistics server sent no list.";
    return !out.rows.empty();
}

bool leaderboardPlace(int category, int board, int pid, modernmenu::BoardRow& out)
{
    ui::ISwiffHost* h = host();
    const int player = pid ? pid : ownProfile();
    if (!h || !player || category < 0 || category > 3 || board < 0)
        return false;
    const std::unique_ptr<SwiffLeaderboardCache> cache(new SwiffLeaderboardCache());
    if (!h->getLeaderboardPlayer(player, cache.get(), boardRequest(category, board)))
        return false;
    modernmenu::BoardPage page;
    readBoard(h, cache.get(), category, board, page);
    for (const modernmenu::BoardRow& row : page.rows)
        if (row.pid == player)
        {
            out = row;
            return true;
        }
    return false;
}

bool awards(int pid, modernmenu::AwardSet& out, std::string& reason)
{
    const int profile = shownProfile(pid, reason);
    ui::ISwiffHost* h = host();
    if (!profile || !h)
        return false;
    IPlayerAwards* catalogue = static_cast<IPlayerAwards*>(h->getPlayerAwards());
    IPlayerAwards::AwardList cached = IPlayerAwards::AwardList();
    const bool answered = h->getCachedAwards(profile, &cached);
    if (!catalogue)
        return false;
    if (!answered)
        reason = "The statistics server did not answer.";

    const auto entry = [h](const IPlayerAwards::Award& award, int level, bool owned) {
        modernmenu::AwardEntry e;
        e.id = award.id;
        e.type = award.type;
        e.level = level;
        e.owned = owned;
        e.name = localised(award.name, award.name.empty() ? std::to_string(award.id) : award.name);
        e.description = localised(award.description, std::string());
        const std::string base = "AWARD_NAME_" + std::to_string(award.id);
        const std::string leaf = award.type == 1 ? base + "_" + std::to_string(level) : base;
        const std::string folder = award.type == 2 ? "Ribbons/" : "";
        e.image = MENU_IMAGES "awards/front/" + folder + leaf + ".png";
        e.lockedImage = MENU_IMAGES "awards/locked/" + folder + (award.type == 1 ? base + "_0" : base) + ".png";
        if (owned)
        {
            const time_t when = static_cast<time_t>(award.when), first = static_cast<time_t>(award.first);
            e.lastDate = h->formatDate(&when);
            e.firstDate = h->formatDate(&first);
        }
        return e;
    };

    const IPlayerAwards::AwardList newest = catalogue->sortListDate(cached, true);
    for (const IPlayerAwards::Award& award : newest.awards)
        if (!award.name.empty())
            out.latest.push_back(entry(award, award.level, true));

    const std::string mod = h->getModName();
    IPlayerAwards::AwardList all = IPlayerAwards::AwardList();
    catalogue->getAllAwards(all);
    std::vector<int> badges;
    for (const IPlayerAwards::Award& definition : all.awards)
    {
        if ((definition.type != 0 && definition.type != 1) || !catalogue->matchModAward(definition.id, mod))
            continue;
        bool listed = false;
        for (const int id : badges)
            listed = listed || id == definition.id;
        if (definition.type == 1 && listed)
            continue;                                  // one badge per id
        // The player's highest level of this award.
        const IPlayerAwards::Award* owned = 0;
        for (const IPlayerAwards::Award& own : cached.awards)
            if (own.id == definition.id && (!owned || own.level > owned->level))
                owned = &own;
        const modernmenu::AwardEntry e = entry(owned ? *owned : definition, owned ? owned->level : 0, owned != 0);
        if (definition.type == 0)
            out.medals.push_back(e);
        else
        {
            badges.push_back(definition.id);
            out.badges.push_back(e);
        }
    }
    const IPlayerAwards::AwardList oldest = catalogue->sortListDate(cached, false);
    for (const IPlayerAwards::Award& award : oldest.awards)
        if (award.type == 2 && catalogue->matchModAward(award.id, mod))
            out.ribbons.push_back(entry(award, award.level, true));
    return true;
}

} } } }

#endif
