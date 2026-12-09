// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.botCommander, engine side. See
// AiBotCommander.h. The AIDLL side (squad membership of the commanding bot) is
// AI/AIDLL/AI/AIBot/OpenBF2BotCommanderSquad.cpp.

#include "AiBotCommander.h"

#if DEDICATED

#include <list>
#include <random>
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
// [CHOSEN, not recovered] The commander wish. The bot profile side tells through
// IOpenBf2BotCommanderWish which bots want the seat. Wishing bots of a team go first; one of them is
// drawn with a weight that grows a little with rank. Without a wishing bot the seat goes to a random
// bot (randomPick, see pickBot). Bots are never moved between teams.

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
};

/// The bots of the team that want the seat and do not refuse it, with their draw weights.
std::vector<DrawCandidate> wishingBots(int team)
{
    std::vector<DrawCandidate> result;
    IOpenBf2BotCommanderWish* const provider = wishProvider();
    if (!provider)
        return result;
    const OpenBf2BotCommanderWishSettings& wish = openBf2BotCommanderWishSettings();
    const long long base = OpenBf2BotCommanderWishSettings::forTeam(wish.baseWeight, team);
    const long long perRank = OpenBf2BotCommanderWishSettings::forTeam(wish.rankWeight, team);
    // Highest weight of one bot, so that the sum cannot overflow.
    const long long kMaxWeight = 1000000000;

    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers(team);
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        world::IPlayer* const player = *it;
        if (!player || player->getTeam() != team || !player->getIsAIPlayer()
            || player->getId() == kLocalPlayerId || !provider->botWantsCommander(player->getId())
            || provider->botRefusesCommander(player->getId()))
            continue;
        const world::PlayerScoreData* const score = player->getScoreData();
        const int rank = score && score->m_rank > 0 ? score->m_rank : 0;   // -1 = no rank
        DrawCandidate candidate;
        candidate.playerId = player->getId();
        candidate.weight = base + perRank * rank;
        // Every wishing bot keeps a chance, also with a zero base weight and rank 0.
        if (candidate.weight < 1)
            candidate.weight = 1;
        if (candidate.weight > kMaxWeight)
            candidate.weight = kMaxWeight;
        result.push_back(candidate);
    }
    return result;
}

/// Weighted draw among the candidates (not empty). Uses its own generator, so the game's random
/// sequence is not touched. The seed is not fixed: a draw cannot be replayed.
int drawBot(const std::vector<DrawCandidate>& candidates)
{
    static std::mt19937 generator((std::random_device())());

    long long total = 0;
    for (std::size_t i = 0; i < candidates.size(); ++i)
        total += candidates[i].weight;
    std::uniform_int_distribution<long long> distribution(0, total - 1);
    const long long draw = distribution(generator);

    std::size_t picked = 0;
    for (long long rest = draw; picked + 1 < candidates.size() && rest >= candidates[picked].weight;
         ++picked)
        rest -= candidates[picked].weight;
    return candidates[picked].playerId;
}

/// Picks a bot for the seat among the bots of the team that do not refuse it: those that lead no
/// squad, or the squad leaders when every such bot leads one. With randomPick on, every bot of that
/// group has the same chance; off, the first one in player list order is taken.
/// @return The player id, or -1 when the team has no bot that may take the seat.
int pickBot(int team)
{
    std::vector<DrawCandidate> others;
    std::vector<DrawCandidate> leaders;
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers(team);
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        world::IPlayer* const player = *it;
        if (!player || player->getTeam() != team || !player->getIsAIPlayer()
            || player->getId() == kLocalPlayerId || refusesCommander(player->getId()))
            continue;
        DrawCandidate candidate;
        candidate.playerId = player->getId();
        candidate.weight = 1;
        (player->getIsSquadLeader() ? leaders : others).push_back(candidate);
    }
    const std::vector<DrawCandidate>& pool = others.empty() ? leaders : others;
    if (pool.empty())
        return -1;
    return isRandomPick(team) ? drawBot(pool) : pool.front().playerId;
}

/// The bot for a free seat, or -1 for none: a draw among the wishing bots, else what the noWish
/// setting says.
int chooseBot(int team)
{
    const std::vector<DrawCandidate> wishing = wishingBots(team);
    if (!wishing.empty())
        return drawBot(wishing);

    const bool leaveFree = OpenBf2BotCommanderWishSettings::forTeam(
                               openBf2BotCommanderWishSettings().noWish, team) != 0;
    return leaveFree ? -1 : pickBot(team);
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

/// Our seated bot does not want the seat, but another bot of the team does: that one takes over.
/// A bot that wants the seat is never replaced, unless it refuses the seat: a refusing bot is taken
/// off, independent of wishReplaces and of the settle time, and the free seat is filled by the
/// normal rule on a later update (or stays free when no bot may take it).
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
    const std::vector<DrawCandidate> wishing = wishingBots(team);
    if (wishing.empty())
        return;
    const int bot = drawBot(wishing);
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
}

} // namespace botcommander
} // namespace hfe
} // namespace dice

#endif // DEDICATED
