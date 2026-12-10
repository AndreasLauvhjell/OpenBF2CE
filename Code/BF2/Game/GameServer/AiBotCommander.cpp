// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.botCommander, engine side. See
// AiBotCommander.h. The AIDLL side (squad membership of the commanding bot) is
// AI/AIDLL/AI/AIBot/OpenBF2BotCommanderSquad.cpp.

#include "AiBotCommander.h"

#if DEDICATED

#include <list>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "../../AI/AIInterface/OpenBF2AiBotCommanderState.h"
#include "../../AI/AIInterface/OpenBF2BotCommanderWish.h"
#include "AiBotCommanderWishSettings.h"
#include "../../Core/ClassManager.h"
#include "../../Core/IBase.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Core/StringUtil.h"
#include "../../Core/System.h"                     // g_system->getExactTime
#include "../../Scene/Object/PlayerManager.h"
#include "../IGame.h"                              // radioMessageFromPlayer
#include "../GameLogic/SquadManager/ISquadManager.h"
#include "../GameLogic/SquadManager/SquadOrder.h"
#include "../GameLogic/SquadManager/SquadManager.h"      // getTeam
#include "../GameLogic/SquadManager/Team.h"
#include "../Objects/IPlayer.h"
#include "../../Scene/Object/PlayerScoreData.h"    // ranks of the wish draw

namespace dice {
namespace hfe {

extern ClassManager* classManager;
extern IBase* squadManager;
OpenBf2AiBotCommanderState* openBf2AiBotCommanderState();   // Game/Main/OpenBF2BotCommanderConsole.cpp

namespace botcommander {
namespace {

// The server's own connection id: events that the strategic AI posts carry it.
const int kServerConnectionId = -1;
// The local player id; never a bot.
const int kLocalPlayerId = 255;
// Longest wait for a running commander election before a bot takes the free seat.
const double kElectionWaitSeconds = 60.0;

double g_electionWaitStart[OpenBf2AiBotCommanderState::kTeamCount] = { -1.0, -1.0 };

ISquadManager* squads()
{
    return static_cast<ISquadManager*>(squadManager);
}

bool isCoop()
{
    if (!settings)
        return false;
    const std::string mode = settings->stringGet("GSGameMode", "gpm_cq");
    return compareIgnoreCase(mode, std::string("gpm_coop")) == 0;
}

world::IPlayer* findPlayer(int playerId)
{
    return (playerId < 0 || !world::playerManager) ? 0 : world::playerManager->getPlayerFromId(playerId);
}

bool isBotPlayer(int playerId)
{
    world::IPlayer* const player = findPlayer(playerId);
    return player && player->getIsAIPlayer();
}

/// True when the seated bot holds the team's commander seat now.
bool isSeatedBotCommanding(const OpenBf2AiBotCommanderState& state, int team)
{
    const int seated = state.seatedBotOf(team);
    return seated != -1 && squads()->getCommander(team) == seated;
}

/// True while a commander application of the team waits for its election.
bool isElectionPending(int team)
{
    const Team* const entry = static_cast<SquadManager*>(squads())->getTeam(team);
    return entry && (entry->m_commanderManager.m_proposedCommander >= 0
                     || !entry->m_commanderManager.m_applicants.empty());
}

// ---------------------------------------------------------------------------------------------
// [CHOSEN, not recovered] The commander draw. The bot profile side tells through
// IOpenBf2BotCommanderWish which bots want the seat. All bots of a team that may take the seat are in
// one weighted draw; a wishing bot gets wishBonus on top of the base and rank weight, so it is favoured
// but does not always win. wishBonus of kExclusiveWishBonus or more draws among the wishing bots only.
// Bots are never moved between teams.

// Time of the first policy update of the round, -1 before it. roundEnd clears it.
double g_wishRoundStart = -1.0;
// Seconds between two looks for a wishing bot while our bot holds the seat.
const double kWishCheckSeconds = 1.0;
double g_nextWishCheck[OpenBf2AiBotCommanderState::kTeamCount] = { 0.0, 0.0 };

IOpenBf2BotCommanderWish* wishProvider()
{
    return classManager ? static_cast<IOpenBf2BotCommanderWish*>(classManager->getSimpleSingleton(
                              std::string(kOpenBf2BotCommanderWishName)))
                        : 0;
}

/// True when the provider says this bot must never be commander. Without a provider nobody refuses.
bool refusesCommander(int playerId)
{
    IOpenBf2BotCommanderWish* const provider = wishProvider();
    return provider && provider->botRefusesCommander(playerId);
}

bool isRandomPick(int team)
{
    return OpenBf2BotCommanderWishSettings::forTeam(openBf2BotCommanderWishSettings().randomPick,
                                                    team) != 0;
}

/// True during the first seconds of a round while the team's pick is a draw (a provider is connected
/// or randomPick is on): the bots join one after another, and a draw should see all of them.
bool isDrawSettling(int team)
{
    const int seconds = openBf2BotCommanderWishSettings().settleSeconds;
    return seconds > 0 && (wishProvider() || isRandomPick(team)) && g_wishRoundStart >= 0.0
        && g_system->getExactTime() - g_wishRoundStart < seconds;
}

struct DrawCandidate
{
    int       playerId;
    long long weight;
    bool      wants;
};

/// True when wishBonus is set so high that wishing bots always go first.
bool isExclusiveWish(int team)
{
    return OpenBf2BotCommanderWishSettings::forTeam(openBf2BotCommanderWishSettings().wishBonus, team)
        >= OpenBf2BotCommanderWishSettings::kExclusiveWishBonus;
}

/// The draw weight of one bot: wishBaseWeight + wishRankWeight * rank (at least 1), plus wishBonus
/// when it wants the seat. In exclusive mode there is no bonus: only wishing bots meet in the draw.
long long drawWeight(world::IPlayer* player, int team, bool wants)
{
    const OpenBf2BotCommanderWishSettings& wish = openBf2BotCommanderWishSettings();
    const long long base = OpenBf2BotCommanderWishSettings::forTeam(wish.baseWeight, team);
    const long long perRank = OpenBf2BotCommanderWishSettings::forTeam(wish.rankWeight, team);
    // Highest base and rank weight of one bot, so that the sum cannot overflow.
    const long long kMaxWeight = 1000000000;

    const world::PlayerScoreData* const score = player ? player->getScoreData() : 0;
    const int rank = score && score->m_rank > 0 ? score->m_rank : 0;   // -1 = no rank
    long long weight = base + perRank * rank;
    // Every bot keeps a chance, also with a zero base weight and rank 0.
    if (weight < 1)
        weight = 1;
    if (weight > kMaxWeight)
        weight = kMaxWeight;
    if (wants && !isExclusiveWish(team))
        weight += OpenBf2BotCommanderWishSettings::forTeam(wish.wishBonus, team);
    return weight;
}

/// The bots of the team that take part in a draw: those that do not refuse the seat and either want
/// it or lead no squad. When there is no such bot, the squad leaders that do not refuse it.
std::vector<DrawCandidate> drawPool(int team)
{
    std::vector<DrawCandidate> pool;
    std::vector<DrawCandidate> leaders;
    IOpenBf2BotCommanderWish* const provider = wishProvider();

    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers(team);
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        world::IPlayer* const player = *it;
        if (!player || player->getTeam() != team || !player->getIsAIPlayer()
            || player->getId() == kLocalPlayerId || refusesCommander(player->getId()))
            continue;
        DrawCandidate candidate;
        candidate.playerId = player->getId();
        candidate.wants = provider && provider->botWantsCommander(player->getId());
        candidate.weight = drawWeight(player, team, candidate.wants);
        (candidate.wants || !player->getIsSquadLeader() ? pool : leaders).push_back(candidate);
    }
    return pool.empty() ? leaders : pool;
}

/// The candidates of the pool that want the seat.
std::vector<DrawCandidate> wishingOf(const std::vector<DrawCandidate>& pool)
{
    std::vector<DrawCandidate> result;
    for (std::size_t i = 0; i < pool.size(); ++i)
        if (pool[i].wants)
            result.push_back(pool[i]);
    return result;
}

long long totalWeight(const std::vector<DrawCandidate>& candidates)
{
    long long total = 0;
    for (std::size_t i = 0; i < candidates.size(); ++i)
        total += candidates[i].weight;
    return total;
}

/// A random number 0 .. total - 1 (total > 0). Uses its own generator, so the game's random
/// sequence is not touched. The seed is not fixed: a draw cannot be replayed.
long long drawNumber(long long total)
{
    static std::mt19937 generator((std::random_device())());
    std::uniform_int_distribution<long long> distribution(0, total - 1);
    return distribution(generator);
}

/// The candidate (list not empty) on which the number of a weighted draw falls.
int botAt(const std::vector<DrawCandidate>& candidates, long long draw)
{
    std::size_t picked = 0;
    for (long long rest = draw; picked + 1 < candidates.size() && rest >= candidates[picked].weight;
         ++picked)
        rest -= candidates[picked].weight;
    return candidates[picked].playerId;
}

// What the seat was last drawn from, for the wishing bots that appear later (replaceByWishingBot).
struct SeatDraw
{
    SeatDraw() : bot(-1), total(0), seenWishing() {}

    int           bot;          // the bot the record belongs to, -1 none
    long long     total;        // sum of the weights that have had their chance
    std::set<int> seenWishing;  // wishing bots that have had their chance
};

SeatDraw g_seatDraw[OpenBf2AiBotCommanderState::kTeamCount];

/// The bot for a free seat, or -1 for none. One weighted draw over drawPool; in exclusive mode over
/// its wishing bots only, when there is one. Without a wishing bot the noWish and randomPick settings
/// apply (randomPick off: the first bot in player list order).
int chooseBot(int team)
{
    std::vector<DrawCandidate> pool = drawPool(team);
    const std::vector<DrawCandidate> wishing = wishingOf(pool);
    if (wishing.empty()
        && OpenBf2BotCommanderWishSettings::forTeam(openBf2BotCommanderWishSettings().noWish, team) != 0)
        return -1;
    if (pool.empty())
        return -1;

    if (isExclusiveWish(team))
    {
        if (!wishing.empty())
            pool = wishing;
        else
            for (std::size_t i = 0; i < pool.size(); ++i)
                pool[i].weight = 1;   // exclusive mode without a wish: every bot the same chance
    }

    const long long total = totalWeight(pool);
    const int bot = (wishing.empty() && !isRandomPick(team)) ? pool.front().playerId
                                                             : botAt(pool, drawNumber(total));

    SeatDraw& record = g_seatDraw[team - 1];
    record.bot = bot;
    record.total = total;
    record.seenWishing.clear();
    for (std::size_t i = 0; i < wishing.size(); ++i)
        record.seenWishing.insert(wishing[i].playerId);
    return bot;
}

/// Seats the bot on the free seat. Returns false when the game refused it.
bool seatBot(OpenBf2AiBotCommanderState& state, int team, int bot)
{
    squads()->setCommander(team, bot);
    if (squads()->getCommander(team) != bot)
        return false;
    // Published only now, so the squad removal inside setCommander runs as retail does.
    state.seatedBot[team - 1] = bot;
    return true;
}

/// wishReplaces: our seated bot does not want the seat and a wishing bot appears that was not in the
/// draw (it joined, or changed to this team). That bot gets the chance it would have had in the draw:
/// it takes the seat with probability own weight / (weights drawn so far + own weight). In exclusive
/// mode any wishing bot takes the seat. A bot that wants the seat is never replaced, unless it refuses
/// the seat: a refusing bot is taken off, independent of wishReplaces and of the settle time, and the
/// free seat is filled by the normal rule on a later update (or stays free when no bot may take it).
void replaceByWishingBot(OpenBf2AiBotCommanderState& state, int team)
{
    IOpenBf2BotCommanderWish* const provider = wishProvider();
    if (!provider)
        return;
    const double now = g_system->getExactTime();
    if (now < g_nextWishCheck[team - 1])
        return;
    g_nextWishCheck[team - 1] = now + kWishCheckSeconds;
    const int old = state.seatedBot[team - 1];
    if (old == -1)
        return;
    if (provider->botRefusesCommander(old))
    {
        // The same steps as a human takeover; the AIDLL then puts the old bot back into a squad.
        squads()->setCommander(team, -1);
        state.seatedBot[team - 1] = -1;
        return;
    }
    if (!openBf2BotCommanderWishSettings().replaces || isDrawSettling(team)
        || provider->botWantsCommander(old))
        return;
    const std::vector<DrawCandidate> wishing = wishingOf(drawPool(team));
    SeatDraw& record = g_seatDraw[team - 1];
    int bot = -1;
    if (isExclusiveWish(team))
    {
        if (!wishing.empty())
            bot = botAt(wishing, drawNumber(totalWeight(wishing)));
    }
    else
    {
        if (record.bot != old)
        {
            // Seated by the game, not by a draw: it stands in the draw with its own weight.
            record.bot = old;
            record.total = drawWeight(findPlayer(old), team, false);
            record.seenWishing.clear();
        }
        std::set<int> present;
        for (std::size_t i = 0; i < wishing.size(); ++i)
        {
            present.insert(wishing[i].playerId);
            if (record.seenWishing.count(wishing[i].playerId))
                continue;
            record.total += wishing[i].weight;
            if (drawNumber(record.total) < wishing[i].weight)
                bot = wishing[i].playerId;
        }
        record.seenWishing.swap(present);
    }
    if (bot == -1)
        return;
    record.bot = bot;
    // The same steps as a human takeover; the AIDLL then puts the old bot back into a squad.
    squads()->setCommander(team, -1);
    state.seatedBot[team - 1] = -1;
    seatBot(state, team, bot);
}

void updateTeam(OpenBf2AiBotCommanderState& state, int team)
{
    int& seated = state.seatedBot[team - 1];
    const int commander = squads()->getCommander(team);

    if (seated != -1 && commander != seated)
        seated = -1;

    if (!isEnabled(team))
    {
        g_electionWaitStart[team - 1] = -1.0;
        if (seated != -1)
        {
            seated = -1;
            squads()->setCommander(team, -1);
        }
        state.active[team - 1] = false;
        return;
    }
    state.active[team - 1] = true;

    if (commander != -1)
    {
        g_electionWaitStart[team - 1] = -1.0;
        if (seated != commander && isBotPlayer(commander))
            seated = commander;   // a bot already held the seat: adopt it
        if (seated == commander)
            replaceByWishingBot(state, team);
        return;
    }

    // A human application that is already being voted on goes first.
    if (isElectionPending(team))
    {
        const double now = g_system->getExactTime();
        if (g_electionWaitStart[team - 1] < 0.0)
            g_electionWaitStart[team - 1] = now;
        if (now - g_electionWaitStart[team - 1] < kElectionWaitSeconds)
            return;
    }
    else
        g_electionWaitStart[team - 1] = -1.0;

    if (isDrawSettling(team))
        return;
    const int bot = chooseBot(team);
    if (bot == -1)
        return;
    seatBot(state, team, bot);
}

// ---------------------------------------------------------------------------------------------
// [CHOSEN, not recovered] The bot commander's radio. In retail the commander's own client sends the
// radio message after an order (HUD 27, BF2.exe 0x7AF960) or after an answer to a request
// (BF2HudManager::respondToRequest): channel TCPlayer, receiver = the squad leader. A bot has no
// client, so the server sends the same message through its radio relay in the bot's name. The retail
// delivery rules stay: a dead commander is not heard by a living leader, and the commander's spam
// allowance applies.

// A squad id is 1..9; index 0 is unused.
const int kRadioSquads = 10;
// Seconds between two order messages to the same squad.
const double kOrderGapSeconds = 5.0;
// The same order (same message, target within kSameTargetMetres) is not repeated within this time.
const double kSameOrderSeconds = 60.0;
const float kSameTargetMetres = 25.0f;
// Seconds before the same answer is sent to the same squad again.
const double kSameReplySeconds = 3.0;

struct RadioMemory
{
    RadioMemory() : message(), time(-1.0), x(0.0f), z(0.0f) {}

    std::string message;
    double      time;       // exact time of the last sent message, -1 never
    float       x;
    float       z;
};

RadioMemory g_orderRadio[OpenBf2AiBotCommanderState::kTeamCount][kRadioSquads];
RadioMemory g_replyRadio[OpenBf2AiBotCommanderState::kTeamCount][kRadioSquads];

/// The state block when our bot holds the commander seat of the team now, else null.
OpenBf2AiBotCommanderState* seatedState(int team)
{
    OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    if (!state || !squadManager || !world::playerManager || !game || !isEnabled(team)
        || !isSeatedBotCommanding(*state, team))
        return 0;
    return state;
}

/// The human leader of the squad, or null.
world::IPlayer* humanLeader(int team, int squadId)
{
    if (squadId <= 0 || squadId >= kRadioSquads)
        return 0;
    world::IPlayer* const leader = findPlayer(squads()->getSquadLeader(team, squadId));
    return (leader && !leader->getIsAIPlayer() && leader->getTeam() == team) ? leader : 0;
}

bool isDown(world::IPlayer* player)
{
    return !player->getIsAlive() || player->getIsManDown();
}

/// Sends the message from the seated bot to the squad leader.
/// @return True when it was handed to the radio relay.
bool sendRadio(OpenBf2AiBotCommanderState& state, int team, world::IPlayer* leader,
               const std::string& message)
{
    world::IPlayer* const bot = findPlayer(state.seatedBotOf(team));
    if (!bot)
        return false;
    // The relay would drop it (playerMessageEvent / filterMessage) after charging the allowance.
    if (isDown(bot) && !isDown(leader))
        return false;
    game->radioMessageFromPlayer(TCPlayer, message, static_cast<unsigned int>(bot->getId()),
                                 static_cast<unsigned int>(leader->getId()), false, true);
    return true;
}

} // anonymous namespace

void radioSquadOrder(int team, int squadId, const SquadOrder& order)
{
    OpenBf2AiBotCommanderState* const state = seatedState(team);
    if (!state)
        return;
    world::IPlayer* const leader = humanLeader(team, squadId);
    if (!leader)
        return;

    // The order-to-message table of the commander's client (BF2.exe 0x7AF960).
    const char* message = "move";
    switch (order.orderId)
    {
    case 5:  message = order.targetNetId > 0 ? "attack_object" : "attack_position"; break;
    case 6:  message = "defend";    break;
    case 7:  message = "repair";    break;
    case 8:  message = "destroy";   break;
    case 9:  message = "req_mines"; break;
    case 10: message = "attack_cp"; break;
    default: break;
    }

    RadioMemory& last = g_orderRadio[team - 1][squadId];
    const double now = g_system->getExactTime();
    const float x = order.points[0].x;
    const float z = order.points[0].z;
    if (last.time >= 0.0)
    {
        const float dx = x - last.x;
        const float dz = z - last.z;
        const bool same = last.message == message
            && dx * dx + dz * dz <= kSameTargetMetres * kSameTargetMetres;
        if (now - last.time < (same ? kSameOrderSeconds : kOrderGapSeconds))
            return;
    }
    if (!sendRadio(*state, team, leader, message))
        return;
    last.message = message;
    last.time = now;
    last.x = x;
    last.z = z;
}

bool radioRequestReply(int team, int squadId, const char* message)
{
    OpenBf2AiBotCommanderState* const state = seatedState(team);
    if (!state)
        return false;
    world::IPlayer* const leader = humanLeader(team, squadId);
    if (!leader)
        return true;

    RadioMemory& last = g_replyRadio[team - 1][squadId];
    const double now = g_system->getExactTime();
    if (last.time >= 0.0 && last.message == message && now - last.time < kSameReplySeconds)
        return true;
    if (sendRadio(*state, team, leader, message))
    {
        last.message = message;
        last.time = now;
    }
    return true;
}

bool isEnabled(int team)
{
    const OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    return state && state->isSwitchOn(team) && isCoop();
}

bool hidesSeatChangeFromAi(int team, world::IPlayer* player)
{
    return player && player->getIsAIPlayer() && isEnabled(team);
}

bool allowsAiCommanderPost(int team, int connectionId)
{
    if (!squadManager || !isEnabled(team))
        return false;
    const int commander = squads()->getCommander(team);
    return connectionId == kServerConnectionId && (commander == -1 || isBotPlayer(commander));
}

bool takeOverFromBot(int team, int applicantId)
{
    if (!isEnabled(team))
        return false;
    const int commander = squads()->getCommander(team);
    if (commander == -1 || commander == applicantId || !isBotPlayer(commander))
        return false;
    world::IPlayer* const applicant = findPlayer(applicantId);
    if (!applicant || applicant->getIsAIPlayer() || applicant->getTeam() != team)
        return false;

    OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    squads()->setCommander(team, -1);
    state->seatedBot[team - 1] = -1;
    squads()->setCommander(team, applicantId);
    return true;
}

bool takeOverByMutiny(int casterId, int targetId)
{
    world::IPlayer* const caster = findPlayer(casterId);
    if (!caster || caster->getIsAIPlayer() || !squadManager)
        return false;
    const int team = caster->getTeam();
    if (!isEnabled(team) || squads()->getCommander(team) != targetId || !isBotPlayer(targetId))
        return false;
    squads()->applyForCommander(team, casterId);
    return true;
}

bool refusesSquadJoin(int team, world::IPlayer* player)
{
    const OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    return state && player && player->getIsCommander()
        && state->seatedBotOf(team) == player->getId();
}

void update()
{
    OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    if (!state || !squadManager || !world::playerManager)
        return;
    if (g_wishRoundStart < 0.0)
        g_wishRoundStart = g_system->getExactTime();
    for (int team = 1; team <= OpenBf2AiBotCommanderState::kTeamCount; ++team)
        updateTeam(*state, team);
}

void roundEnd()
{
    g_wishRoundStart = -1.0;
    for (int i = 0; i < OpenBf2AiBotCommanderState::kTeamCount; ++i)
        g_seatDraw[i].bot = -1;
}

} // namespace botcommander
} // namespace hfe
} // namespace dice

#endif // DEDICATED
