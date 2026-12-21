// [CHOSEN, not recovered] Personal mod: per-name bot profiles. See BotProfileManager.h.
//
// Console, all on the openbf2 object; names with spaces are quoted, lists use commas:
//   openbf2.sv.ai.profile.add "Name"
//   openbf2.sv.ai.profile.chance "Name" 0..1
//   openbf2.sv.ai.profile.mapChance "Name" <levelFolder>[,<levelFolder>...] 0..1
//   openbf2.sv.ai.profile.appearsOnOtherMaps "Name" 0|1
//   openbf2.sv.ai.profile.skill "Name" 0..1
//   openbf2.sv.ai.profile.kit "Name" Kit[,Kit...]   (Specops Sniper Assault Support Engineer Medic AT)
//   openbf2.sv.ai.profile.team "Name" 1|2|Faction[,Faction...]   (US EU CH MEC)
//   openbf2.sv.ai.profile.squadLeader "Name" 0|1   (0 never leads, 1 leads)
//   openbf2.sv.ai.profile.wantsCommander "Name" 0|1
//   openbf2.sv.ai.profile.neverCommander "Name" 0|1   (wins over wantsCommander)
//   openbf2.sv.ai.profile.log 0|1

#include "BotProfileManager.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <random>
#include <sstream>

#include "../../../../Core/ConsoleObjectBase.h"
#include "../../../../Core/ConsoleObjectMacro.h"
#include "../../../../Core/OpenBF2BotSettings.h"
#include "../../../../Core/SettingsRepostitory.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"              // IAIGame::getLevelPath
#include "../../../AIInterface/BFKnowledge/BFSquad.h"             // IBFSquad leader calls
#include "../../../AIInterface/BFKnowledge/KitTemplateManager.h"
#include "../AIBot/BotMain.h"                                     // Bot::getPlayer
#include "../AIBot/SquadCoordinator.h"
#include "../AIBot/SquadManager.h"
#include "../AIBot/SquadMember.h"
#include "AISettings.h"                                           // AISettings::hasBotName
#include "AIStreamOperators.h"                                    // operator>>(KitType)
#include "BotManager.h"                                           // IBotManager
#include "CommonSingletonServer.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {

// BotManager sizes its player id table to this many entries.
const int kMaxPlayerIds = 256;

// GameServer::createPlayerWithValidName keeps this many characters of a player name.
const std::string::size_type kPlayerNameLength = 27;

// Roster draws tried while looking for a name that the rules leave free.
const int kMaxRosterDraws = 4096;

const int kKitCount = 13;   // KitType values run from 0 to 12; 13 means no kit

// sideFor's answers besides the side numbers 1 and 2.
const int kAnySide = 0;
const int kNotOnThisLevel = -1;

// Profile::squadLeader values.
const int kLeaderAny = 0;
const int kLeaderNever = 1;     // squadLeader 0
const int kLeaderAlways = 2;    // squadLeader 1

// Game seconds between two squad leader passes.
const double kSquadCheckInterval = 1.0;

const char* const kConsoleTag = "openbf2.botprofiles";

// [TEMP] Test log, in its own file: OPENBF2_BOTPROFILE_LOG, else openbf2.botprofiles.log in the
// working directory. Nothing is written until a profile command runs.
bool s_logEnabled = true;

void logLine(const std::string& line)
{
    if (!s_logEnabled)
        return;
    static std::ofstream out;
    if (!out.is_open())
    {
        const char* const path = std::getenv("OPENBF2_BOTPROFILE_LOG");
        out.open(path && *path ? path : "openbf2.botprofiles.log", std::ios::out | std::ios::app);
    }
    out << "[TEMP botprofile] " << line << std::endl;
}

std::string toLower(std::string text)
{
    for (std::string::size_type i = 0; i < text.size(); ++i)
        if (text[i] >= 'A' && text[i] <= 'Z')
            text[i] = static_cast<char>(text[i] - 'A' + 'a');
    return text;
}

std::string toUpper(std::string text)
{
    for (std::string::size_type i = 0; i < text.size(); ++i)
        if (text[i] >= 'a' && text[i] <= 'z')
            text[i] = static_cast<char>(text[i] - 'a' + 'A');
    return text;
}

// The words of a comma separated console argument.
std::vector<std::string> splitList(std::string list)
{
    std::replace(list.begin(), list.end(), ',', ' ');
    std::istringstream in(list);
    std::vector<std::string> words;
    std::string word;
    while (in >> word)
        words.push_back(word);
    return words;
}

// A faction as the level scripts name it (gameLogic.setTeamName), or empty when unknown.
std::string levelFactionName(const std::string& spelling)
{
    const std::string name = toUpper(spelling);
    if (name == "US" || name == "USMC")
        return "US";
    if (name == "CH" || name == "PLA" || name == "PLC" || name == "CHINA")
        return "CH";
    if (name == "MEC" || name == "EU")
        return name;
    return std::string();
}

// The faction the current level gives a side, upper case.
std::string sideFaction(int side)
{
    const std::string none;
    return toUpper(::dice::hfe::settings->stringGet(
        std::string(side == 1 ? kTeam1NameSetting : kTeam2NameSetting), none));
}

// The last component of the level path, lower case: "Levels/Dalian_plant" -> "dalian_plant".
std::string currentLevelFolder()
{
    IAIGame* const game = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame);
    if (!game)
        return std::string();
    std::string path = game->getLevelPath();
    while (!path.empty() && (path[path.size() - 1] == '/' || path[path.size() - 1] == '\\'))
        path.erase(path.size() - 1);
    const std::string::size_type slash = path.find_last_of("/\\");
    if (slash != std::string::npos)
        path.erase(0, slash + 1);
    return toLower(path);
}

bool isInGame(const std::string& playerName)
{
    return static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)
               ->getPlayerIdFromName(playerName) != -1;
}

// A private generator: profile draws must not shift the AI's AIRandom sequence.
float randomUnit()
{
    static std::mt19937 generator((std::random_device())());
    return static_cast<float>(static_cast<double>(generator()) * (1.0 / 4294967296.0));
}

bool isUnitValue(float value)
{
    return value >= 0.0f && value <= 1.0f;
}

} // anonymous namespace

BotProfileManager* BotProfileManager::m_instance = 0;

BotProfileManager::Profile::Profile()
    : chance(-1.0f)
    , appearsOnOtherMaps(true)
    , skill(-1.0f)
    , team(0)
    , squadLeader(kLeaderAny)
    , wantsCommander(false)
    , neverCommander(false)
    , decided(false)
    , controlled(false)
    , joins(false)
    , effectiveChance(0.0f)
    , skillLogged(false)
    , wishLogged(false)
{
}

BotProfileManager::BotProfileManager()
    : m_hasJoinRule(false)
    , m_hasSkill(false)
    , m_hasKit(false)
    , m_hasTeam(false)
    , m_hasFaction(false)
    , m_hasSquadRule(false)
    , m_hasCommanderWish(false)
    , m_hasNeverCommander(false)
    , m_squadCheckTime(0.0)
    , m_initialFill(false)
    , m_sidesCounted(false)
    , m_pickedByRule(false)
{
    m_ruleBots[0] = m_ruleBots[1] = m_ruleBots[2] = 0;
    m_wishBots[0] = m_wishBots[1] = m_wishBots[2] = 0;
    m_instance = this;
}

BotProfileManager::~BotProfileManager()
{
    if (m_instance == this)
        m_instance = 0;
}

void BotProfileManager::add(const std::string& name)
{
    if (name.empty())
    {
        logLine("add: empty name ignored");
        return;
    }
    if (findByName(name))
    {
        logLine("add: '" + name + "' already exists");
        return;
    }
    Profile profile;
    profile.name = name;
    profile.playerName = name.substr(0, kPlayerNameLength);
    m_profiles.push_back(profile);
    logLine("add: '" + name + "'");
}

void BotProfileManager::setChance(const std::string& name, float chance)
{
    Profile* const profile = findForSetter("chance", name);
    if (!profile)
        return;
    if (!isUnitValue(chance))
    {
        logLine("chance: '" + name + "' value outside 0..1 ignored");
        return;
    }
    profile->chance = chance;
    profile->decided = false;
    updateFlags();
    std::ostringstream line;
    line << "chance: '" << name << "' = " << chance;
    logLine(line.str());
}

void BotProfileManager::setMapChance(const std::string& name, const std::string& levelFolders,
                                     float chance)
{
    Profile* const profile = findForSetter("mapChance", name);
    if (!profile)
        return;
    const std::vector<std::string> levels = splitList(levelFolders);
    if (levels.empty() || !isUnitValue(chance))
    {
        logLine("mapChance: '" + name + "' needs a level folder and a value in 0..1");
        return;
    }
    for (std::vector<std::string>::const_iterator it = levels.begin(); it != levels.end(); ++it)
        profile->mapChance[toLower(*it)] = chance;
    profile->decided = false;
    updateFlags();
    std::ostringstream line;
    line << "mapChance: '" << name << "' " << toLower(levelFolders) << " = " << chance;
    logLine(line.str());
}

void BotProfileManager::setAppearsOnOtherMaps(const std::string& name, int appears)
{
    Profile* const profile = findForSetter("appearsOnOtherMaps", name);
    if (!profile)
        return;
    profile->appearsOnOtherMaps = appears != 0;
    profile->decided = false;
    updateFlags();
    logLine("appearsOnOtherMaps: '" + name + (appears != 0 ? "' = 1" : "' = 0"));
}

void BotProfileManager::setSkill(const std::string& name, float skill)
{
    Profile* const profile = findForSetter("skill", name);
    if (!profile)
        return;
    if (!isUnitValue(skill))
    {
        logLine("skill: '" + name + "' value outside 0..1 ignored");
        return;
    }
    profile->skill = skill;
    profile->skillLogged = false;
    updateFlags();
    std::ostringstream line;
    line << "skill: '" << name << "' = " << skill;
    logLine(line.str());
}

void BotProfileManager::setKit(const std::string& name, const std::string& kits)
{
    Profile* const profile = findForSetter("kit", name);
    if (!profile)
        return;
    const std::vector<std::string> words = splitList(kits);
    std::vector<int> allowed;
    for (std::vector<std::string>::const_iterator it = words.begin(); it != words.end(); ++it)
    {
        std::istringstream one(*it);
        KitType type = static_cast<KitType>(kKitCount);
        one >> type;
        if (static_cast<int>(type) >= kKitCount)
        {
            logLine("kit: '" + name + "' unknown kit '" + *it + "', command ignored");
            return;
        }
        if (std::find(allowed.begin(), allowed.end(), static_cast<int>(type)) == allowed.end())
            allowed.push_back(static_cast<int>(type));
    }
    if (allowed.empty())
    {
        logLine("kit: '" + name + "' no kit given");
        return;
    }
    profile->kits = allowed;
    updateFlags();
    logLine("kit: '" + name + "' = " + kits);
}

void BotProfileManager::setTeam(const std::string& name, const std::string& team)
{
    Profile* const profile = findForSetter("team", name);
    if (!profile)
        return;
    int side = 0;
    std::vector<std::string> factions;
    if (team == "1" || team == "2")
    {
        side = team == "1" ? 1 : 2;
    }
    else
    {
        const std::vector<std::string> words = splitList(team);
        for (std::vector<std::string>::const_iterator it = words.begin(); it != words.end(); ++it)
        {
            const std::string faction = levelFactionName(*it);
            if (faction.empty())
            {
                logLine("team: '" + name + "' unknown team '" + *it + "', command ignored");
                return;
            }
            factions.push_back(faction);
        }
        if (factions.empty())
        {
            logLine("team: '" + name + "' no team given");
            return;
        }
    }
    profile->team = side;
    profile->factions = factions;
    profile->decided = false;
    updateFlags();
    logLine("team: '" + name + "' = " + team);
}

void BotProfileManager::setSquadLeader(const std::string& name, const std::string& value)
{
    Profile* const profile = findForSetter("squadLeader", name);
    if (!profile)
        return;
    if (value != "0" && value != "1")
    {
        logLine("squadLeader: '" + name + "' needs 0 or 1, not '" + value + "'");
        return;
    }
    profile->squadLeader = value == "0" ? kLeaderNever : kLeaderAlways;
    profile->leaderRefusal.clear();
    updateFlags();
    logLine("squadLeader: '" + name + "' = " + value);
}

void BotProfileManager::setWantsCommander(const std::string& name, int wants)
{
    Profile* const profile = findForSetter("wantsCommander", name);
    if (!profile)
        return;
    profile->wantsCommander = wants != 0;
    profile->wishLogged = false;
    updateFlags();
    logLine("wantsCommander: '" + name + (wants != 0 ? "' = 1" : "' = 0"));
    warnCommanderConflict(*profile);
}

void BotProfileManager::setNeverCommander(const std::string& name, int never)
{
    Profile* const profile = findForSetter("neverCommander", name);
    if (!profile)
        return;
    profile->neverCommander = never != 0;
    updateFlags();
    logLine("neverCommander: '" + name + (never != 0 ? "' = 1" : "' = 0"));
    warnCommanderConflict(*profile);
}

// [CHOSEN, not recovered] A profile with both flags never wants the seat.
void BotProfileManager::warnCommanderConflict(const Profile& profile)
{
    if (profile.wantsCommander && profile.neverCommander)
        logLine("warning: '" + profile.name + "' has wantsCommander 1 and neverCommander 1;"
                " neverCommander wins");
}

BotProfileManager::Profile* BotProfileManager::findBotByPlayerId(int playerId)
{
    if (playerId < 0 || playerId >= kMaxPlayerIds || !IBotManager::instance)
        return 0;
    return findByBot(IBotManager::instance->getBotFromPlayerId(playerId));
}

// [CHOSEN, not recovered] The commander asks often, so only the first yes of a population is
// logged.
bool BotProfileManager::botWantsCommander(int playerId)
{
    if (!m_hasCommanderWish)
        return false;
    Profile* const profile = findBotByPlayerId(playerId);
    if (!profile || !profile->wantsCommander || profile->neverCommander)
        return false;
    if (!profile->wishLogged)                   // [TEMP]
    {
        profile->wishLogged = true;
        std::ostringstream line;
        line << "wish asked: '" << profile->name << "' player " << playerId << " wants commander";
        logLine(line.str());
    }
    return true;
}

bool BotProfileManager::botRefusesCommander(int playerId)
{
    if (!m_hasNeverCommander)
        return false;
    const Profile* const profile = findBotByPlayerId(playerId);
    return profile && profile->neverCommander;
}

void BotProfileManager::updateSquadLeaders(double gameTime)
{
    // The absolute difference also covers a game clock that restarted with a new level.
    if (!m_hasSquadRule || std::fabs(gameTime - m_squadCheckTime) < kSquadCheckInterval)
        return;
    m_squadCheckTime = gameTime;
    for (std::vector<Profile>::iterator it = m_profiles.begin(); it != m_profiles.end(); ++it)
        if (it->squadLeader != kLeaderAny)
            applySquadLeaderRule(*it);
}

// [CHOSEN, not recovered] Squads are never changed here, so each has at most one leader to give: a
// squad with several squadLeader 1 bots keeps the others as normal members.
void BotProfileManager::applySquadLeaderRule(Profile& profile)
{
    const int playerId = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)
                             ->getPlayerIdFromName(profile.playerName);
    if (playerId == -1 || !SquadManager::m_instance)
        return;
    Bot* const bot = IBotManager::instance->getBotFromPlayerId(playerId);
    if (!bot)
        return;
    const int side = bot->getSide();
    if (side != 1 && side != 2)
        return;
    SquadCoordinator* const squad = SquadManager::m_instance->getSquadFromPlayer(playerId, side);
    if (!squad)
        return;

    const int squadId = squad->getSquadId() + 1;
    IBFSquad* const engine = static_cast<IBFSquad*>(CommonSingletonServer::m_iBFSquad);
    SquadMember* self = 0;
    SquadMember* leader = 0;
    SquadMember* successor = 0;
    const Profile* leaderProfile = 0;
    int successorRank = -1;                     // 0 human, 1 bot, 2 always bot
    const int count = squad->getNumberOfSquadMembers();
    for (int i = 0; i < count; ++i)
    {
        SquadMember* const member = squad->getSquadMember(i);
        const Profile* const other = findByPlayerName(member->getPlayer()->getName());
        const bool isSelf = member->getPlayerId() == playerId;
        if (isSelf)
            self = member;
        if (engine->isSquadLeader(squadId, member->getPlayer()))
        {
            leader = member;
            leaderProfile = other;
        }
        if (isSelf || (other && other->squadLeader == kLeaderNever))
            continue;
        const int rank = !member->isBot() ? 0
                         : (other && other->squadLeader == kLeaderAlways ? 2 : 1);
        if (rank > successorRank)
        {
            successor = member;
            successorRank = rank;
        }
    }
    if (!self || !leader)
        return;

    SquadMember* next = 0;
    const char* refusal = 0;
    if (profile.squadLeader == kLeaderNever)
    {
        if (leader == self)
        {
            next = successor;
            if (!next)
                refusal = "0: stays leader, no other member may lead";
        }
    }
    else if (leader != self)
    {
        if (!leader->isBot())
            refusal = "1: a human leads";
        else if (leaderProfile && leaderProfile->squadLeader == kLeaderAlways)
            refusal = "1: another squadLeader 1 bot leads";
        else
            next = self;
    }
    if (refusal)
    {
        std::ostringstream line;                // [TEMP] once, until the situation changes
        line << "squadLeader refused: team " << side << " squad " << squadId << " '" << profile.name
             << "' (" << refusal << ", leader '" << leader->getPlayer()->getName() << "')";
        if (line.str() != profile.leaderRefusal)
        {
            profile.leaderRefusal = line.str();
            logLine(profile.leaderRefusal);
        }
        return;
    }
    profile.leaderRefusal.clear();
    if (!next)
        return;

    std::ostringstream line;                    // [TEMP]
    line << "squadLeader: team " << side << " squad " << squadId << " '"
         << leader->getPlayer()->getName() << "' -> '" << next->getPlayer()->getName()
         << "' (rule of '" << profile.name << "')";
    logLine(line.str());
    engine->assignAsSquadLeader(squadId, next->getPlayer());
    // SquadCoordinator::updateSquadLeader stops at the first leader it finds, so a later
    // member would keep its old flag.
    leader->setIsSquadLeader(false);
}

void BotProfileManager::beginSpawn(int activeBots)
{
    m_initialFill = activeBots == 0;
    if (!m_initialFill || m_profiles.empty())
        return;
    for (std::vector<Profile>::iterator it = m_profiles.begin(); it != m_profiles.end(); ++it)
    {
        it->decided = false;
        it->skillLogged = false;
        it->wishLogged = false;
        it->leaderRefusal.clear();
    }
    m_sidesCounted = false;
    m_ruleBots[1] = m_ruleBots[2] = 0;
    m_wishBots[1] = m_wishBots[2] = 0;
    logLine("new population on level '" + currentLevelFolder() + "', team 1 '" + sideFaction(1)
            + "', team 2 '" + sideFaction(2) + "'");
}

void BotProfileManager::chooseBotName(std::string& name)
{
    m_pickedByRule = false;
    if (!m_hasJoinRule && !m_hasFaction)
        return;

    IAISettings* const settings = static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings);
    decide(settings);
    if (m_initialFill && !m_sidesCounted)
        countFixedSides();

    // Certain profiles (chance 1) take the first slots, then the ones that won their draw.
    for (int pass = 0; pass < 2; ++pass)
    {
        for (std::vector<Profile>::const_iterator it = m_profiles.begin(); it != m_profiles.end(); ++it)
        {
            const bool certain = it->effectiveChance >= 1.0f;
            if (it->controlled && it->joins && certain == (pass == 0) && !isInGame(it->playerName))
            {
                name = it->name;
                m_pickedByRule = true;
                logLine("pick: '" + name + (certain ? "' (certain)" : "' (drawn)"));
                return;
            }
        }
    }

    for (int draw = 0; draw < kMaxRosterDraws; ++draw)
    {
        const std::string& candidate = settings->getBotName();
        const Profile* const profile = findByName(candidate);
        if (!profile || (!profile->controlled && sideFor(*profile) != kNotOnThisLevel))
        {
            name = candidate;
            return;
        }
        logLine("skip roster name '" + candidate + "'");
    }
    logLine("no free roster name; addBot draws the next one");
}

void BotProfileManager::chooseTeam(const std::string& name, int& side)
{
    const bool byRule = m_pickedByRule;
    m_pickedByRule = false;
    if (!byRule && !m_hasTeam && !m_hasCommanderWish)
        return;
    const Profile* const profile = findByName(name);
    if (!profile)
        return;

    int chosen = sideFor(*profile);
    const bool fixed = chosen > kAnySide;
    if (!fixed)
    {
        // Without a team rule only the first fill is spread; later the game's balance decides.
        if (!m_initialFill || (!byRule && !profile->wantsCommander))
            return;
        chosen = spreadSide(*profile);
    }
    else if (!byRule && m_initialFill && profile->wantsCommander)
    {
        ++m_wishBots[chosen];                   // countFixedSides saw only joining profiles
    }
    std::ostringstream line;
    line << "side: '" << name << "' team " << chosen << (fixed ? " (team rule)" : " (spread)")
         << ", game offered " << side;
    if (profile->wantsCommander)
        line << ", wants commander (wishing bots " << m_wishBots[1] << "/" << m_wishBots[2] << ")";
    logLine(line.str());
    side = chosen;
}

bool BotProfileManager::isTeamLocked(const std::string& playerName)
{
    if (!m_hasTeam)
        return false;
    const Profile* const profile = findByPlayerName(playerName);
    return profile && sideFor(*profile) > kAnySide;
}

void BotProfileManager::noteFilteredName(const std::string& name, bool removed)
{
    logLine("NSFW filter: '" + name + (removed ? "' removed" : "' not in the roster"));
}

float BotProfileManager::botSkill(const Bot* bot)
{
    IAISettings* const settings = static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings);
    BotProfileManager* const self = m_instance;
    if (self && self->m_hasSkill)
    {
        Profile* const profile = self->findByBot(bot);
        if (profile && profile->skill >= 0.0f)
        {
            if (!profile->skillLogged)
            {
                profile->skillLogged = true;
                std::ostringstream line;
                line << "skill used: '" << profile->name << "' " << profile->skill
                     << " (global " << settings->getBotSkill() << ")";
                logLine(line.str());
            }
            return profile->skill;
        }
    }
    return settings->getBotSkill();
}

int BotProfileManager::botKit(const Bot* bot, int chosenKit)
{
    BotProfileManager* const self = m_instance;
    if (!self || !self->m_hasKit)
        return chosenKit;
    const Profile* const profile = self->findByBot(bot);
    if (!profile || profile->kits.empty())
        return chosenKit;

    const std::vector<IKitTemplate*>& templates =
        static_cast<IKitTemplateManager*>(CommonSingletonServer::m_iKitTemplateManager)->getAllTemplates();
    std::vector<int> available;
    for (std::vector<int>::const_iterator it = profile->kits.begin(); it != profile->kits.end(); ++it)
        if (*it < static_cast<int>(templates.size()) && templates[*it])
            available.push_back(*it);

    std::ostringstream line;
    if (available.empty())
    {
        line << "kit unavailable: '" << profile->name << "' no allowed kit in this mod, keeps " << chosenKit;
        logLine(line.str());
        return chosenKit;
    }
    int kit = chosenKit;
    if (std::find(available.begin(), available.end(), chosenKit) == available.end())
    {
        const std::size_t draw = static_cast<std::size_t>(randomUnit() * available.size());
        kit = available[std::min(draw, available.size() - 1)];
    }
    line << "kit used: '" << profile->name << "' " << kit << " (selector chose " << chosenKit << ")";
    logLine(line.str());
    return kit;
}

BotProfileManager::Profile* BotProfileManager::findByName(const std::string& name)
{
    for (std::vector<Profile>::iterator it = m_profiles.begin(); it != m_profiles.end(); ++it)
        if (it->name == name)
            return &*it;
    return 0;
}

BotProfileManager::Profile* BotProfileManager::findByPlayerName(const std::string& playerName)
{
    for (std::vector<Profile>::iterator it = m_profiles.begin(); it != m_profiles.end(); ++it)
        if (it->playerName == playerName)
            return &*it;
    return 0;
}

BotProfileManager::Profile* BotProfileManager::findByBot(const Bot* bot)
{
    IAIPlayer* const player = bot ? bot->getPlayer() : 0;
    if (!player || !player->getPlayer())
        return 0;
    return findByPlayerName(player->getName());
}

BotProfileManager::Profile* BotProfileManager::findForSetter(const char* command,
                                                             const std::string& name)
{
    Profile* const profile = findByName(name);
    if (!profile)
        logLine(std::string(command) + ": no profile '" + name + "', use add first");
    return profile;
}

void BotProfileManager::decide(IAISettings* settings)
{
    std::string level;
    bool haveLevel = false;
    for (std::vector<Profile>::iterator it = m_profiles.begin(); it != m_profiles.end(); ++it)
    {
        if (it->decided)
            continue;
        if (!haveLevel)
        {
            level = currentLevelFolder();
            haveLevel = true;
        }
        it->decided = true;
        it->joins = false;

        const std::map<std::string, float>::const_iterator onMap = it->mapChance.find(level);
        const bool fromMap = onMap != it->mapChance.end();
        const bool keptOff = !fromMap && !it->appearsOnOtherMaps && !it->mapChance.empty();
        if (!it->appearsOnOtherMaps && it->mapChance.empty())
            logLine("join: '" + it->name + "' appearsOnOtherMaps 0 needs a map list, ignored");
        it->controlled = fromMap || keptOff || it->chance >= 0.0f;
        if (!it->controlled)
        {
            logLine("join: '" + it->name + "' has no join rule on '" + level + "', normal roster rotation"
                    + (sideFor(*it) == kNotOnThisLevel ? " (but its factions are not here)" : ""));
            continue;
        }
        it->effectiveChance = fromMap ? onMap->second : (keptOff ? 0.0f : it->chance);

        // IAISettings has one implementation, AISettings, in this module.
        if (!static_cast<const AISettings*>(settings)->hasBotName(it->name))
        {
            logLine("join: '" + it->name + "' is not in the bot name roster, stays out");
            continue;
        }
        if (sideFor(*it) == kNotOnThisLevel)
        {
            logLine("join: '" + it->name + "' has none of its factions on '" + level + "', stays out");
            continue;
        }

        std::ostringstream line;
        line << "join: '" << it->name << "' level '" << level << "' "
             << (fromMap ? "mapChance " : (keptOff ? "not in its map list, chance " : "chance "))
             << it->effectiveChance;
        if (it->effectiveChance >= 1.0f)
            it->joins = true;
        else if (it->effectiveChance > 0.0f)
        {
            const float roll = randomUnit();
            it->joins = roll < it->effectiveChance;
            line << " roll " << roll;
        }
        line << (it->joins ? " -> joins" : " -> stays out");
        logLine(line.str());
    }
}

// [CHOSEN, not recovered] The side for a profiled bot without a fixed one. Bots that want to be
// commander first even out among themselves, with a random start; the others go to the side with
// fewer profiled bots.
int BotProfileManager::spreadSide(const Profile& profile)
{
    const int* const counts = profile.wantsCommander ? m_wishBots : m_ruleBots;
    int side;
    if (counts[1] != counts[2])
        side = counts[1] < counts[2] ? 1 : 2;
    else
        side = randomUnit() < 0.5f ? 1 : 2;
    ++m_ruleBots[side];
    if (profile.wantsCommander)
        ++m_wishBots[side];
    return side;
}

// Joining profiles with a fixed side count before the others are spread around them.
void BotProfileManager::countFixedSides()
{
    m_sidesCounted = true;
    for (std::vector<Profile>::const_iterator it = m_profiles.begin(); it != m_profiles.end(); ++it)
    {
        if (!it->controlled || !it->joins)
            continue;
        const int side = sideFor(*it);
        if (side <= kAnySide)
            continue;
        ++m_ruleBots[side];
        if (it->wantsCommander)
            ++m_wishBots[side];
    }
}

void BotProfileManager::updateFlags()
{
    m_hasJoinRule = false;
    m_hasSkill = false;
    m_hasKit = false;
    m_hasTeam = false;
    m_hasFaction = false;
    m_hasSquadRule = false;
    m_hasCommanderWish = false;
    m_hasNeverCommander = false;
    for (std::vector<Profile>::const_iterator it = m_profiles.begin(); it != m_profiles.end(); ++it)
    {
        if (it->chance >= 0.0f || !it->mapChance.empty())
            m_hasJoinRule = true;
        if (it->skill >= 0.0f)
            m_hasSkill = true;
        if (!it->kits.empty())
            m_hasKit = true;
        if (it->team != 0 || !it->factions.empty())
            m_hasTeam = true;
        if (!it->factions.empty())
            m_hasFaction = true;
        if (it->squadLeader != kLeaderAny)
            m_hasSquadRule = true;
        if (it->wantsCommander && !it->neverCommander)
            m_hasCommanderWish = true;
        if (it->neverCommander)
            m_hasNeverCommander = true;
    }
}

// The side a profile's team rule asks for on this level: 1, 2, kAnySide (no rule, or its factions
// hold both sides) or kNotOnThisLevel.
int BotProfileManager::sideFor(const Profile& profile)
{
    if (profile.team != 0)
        return profile.team;
    if (profile.factions.empty())
        return kAnySide;
    const bool first = std::find(profile.factions.begin(), profile.factions.end(), sideFaction(1))
                       != profile.factions.end();
    const bool second = std::find(profile.factions.begin(), profile.factions.end(), sideFaction(2))
                        != profile.factions.end();
    if (first && second)
        return kAnySide;
    if (first)
        return 1;
    return second ? 2 : kNotOnThisLevel;
}

namespace {

void botProfileAdd(const std::string& name)
{
    BotProfileManager::m_instance->add(name);
}

void botProfileChance(const std::string& name, float chance)
{
    BotProfileManager::m_instance->setChance(name, chance);
}

void botProfileMapChance(const std::string& name, const std::string& levels, float chance)
{
    BotProfileManager::m_instance->setMapChance(name, levels, chance);
}

void botProfileAppearsOnOtherMaps(const std::string& name, int appears)
{
    BotProfileManager::m_instance->setAppearsOnOtherMaps(name, appears);
}

void botProfileSkill(const std::string& name, float skill)
{
    BotProfileManager::m_instance->setSkill(name, skill);
}

void botProfileKit(const std::string& name, const std::string& kits)
{
    BotProfileManager::m_instance->setKit(name, kits);
}

void botProfileTeam(const std::string& name, const std::string& team)
{
    BotProfileManager::m_instance->setTeam(name, team);
}

void botProfileSquadLeader(const std::string& name, const std::string& value)
{
    BotProfileManager::m_instance->setSquadLeader(name, value);
}

void botProfileWantsCommander(const std::string& name, int wants)
{
    BotProfileManager::m_instance->setWantsCommander(name, wants);
}

void botProfileNeverCommander(const std::string& name, int never)
{
    BotProfileManager::m_instance->setNeverCommander(name, never);
}

// [TEMP]
void botProfileLog(int enabled)
{
    s_logEnabled = enabled != 0;
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(sv.ai.profile.add, botProfileAdd,
                                   BotProfileManager::m_instance != 0, std::string, kConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ai.profile.chance, botProfileChance,
                                   BotProfileManager::m_instance != 0, std::string, float, kConsoleTag)
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(sv.ai.profile.mapChance, botProfileMapChance,
                                   BotProfileManager::m_instance != 0, std::string, std::string, float,
                                   kConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ai.profile.appearsOnOtherMaps, botProfileAppearsOnOtherMaps,
                                   BotProfileManager::m_instance != 0, std::string, int, kConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ai.profile.skill, botProfileSkill,
                                   BotProfileManager::m_instance != 0, std::string, float, kConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ai.profile.kit, botProfileKit,
                                   BotProfileManager::m_instance != 0, std::string, std::string,
                                   kConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ai.profile.team, botProfileTeam,
                                   BotProfileManager::m_instance != 0, std::string, std::string,
                                   kConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ai.profile.squadLeader, botProfileSquadLeader,
                                   BotProfileManager::m_instance != 0, std::string, std::string,
                                   kConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ai.profile.wantsCommander, botProfileWantsCommander,
                                   BotProfileManager::m_instance != 0, std::string, int, kConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ai.profile.neverCommander, botProfileNeverCommander,
                                   BotProfileManager::m_instance != 0, std::string, int, kConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(sv.ai.profile.log, botProfileLog,
                                   BotProfileManager::m_instance != 0, int, kConsoleTag)

std::list<ConsoleObject*>& botProfileConsoleObjects()
{
    return consoleBindingList(kConsoleTag);
}

} // namespace ai
} // namespace hfe
} // namespace dice
