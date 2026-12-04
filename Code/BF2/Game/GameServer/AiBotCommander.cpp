// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.botCommander, engine side. See
// AiBotCommander.h. The AIDLL side (squad membership of the commanding bot) is
// AI/AIDLL/AI/AIBot/OpenBF2BotCommanderSquad.cpp.

#include "AiBotCommander.h"

#if DEDICATED

#include <cstdio>
#include <cstring>
#include <list>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "../../AI/AIInterface/OpenBF2AiBotCommanderLog.h"   // [TEMP] botcmd log
#include "../../AI/AIInterface/OpenBF2AiBotCommanderState.h"
#include "../../AI/AIInterface/OpenBF2BotCommanderWish.h"
#include "AiBotCommanderWishSettings.h"
#include "../../Core/ClassManager.h"
#include "../../Core/IBase.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Core/StringUtil.h"
#include "../../Core/System.h"                     // g_system->getExactTime, WorldPref
#include "../../Core/TempLog.h"                    // [TEMP] openbf2.sv.debug.log
#include "../../Scene/Object/PlayerManager.h"
#include "../IGame.h"                              // radioMessageFromPlayer
#include "../GameLogic/SquadManager/ISquadManager.h"
#include "../GameLogic/SquadManager/SquadOrder.h"
#include "../GameLogic/SquadManager/SquadManager.h"      // getTeam
#include "../GameLogic/SquadManager/Team.h"
#include "../Objects/IObject.h"                    // [TEMP] the weapon name of a kill
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../../Scene/Object/PlayerScoreData.h"    // ranks; [TEMP] the summary's score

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

// ---------------------------------------------------------------------------------------------
// [TEMP] The botcmd test log, engine side. It only reads game state.
// [RETIRE-WHEN: bot-commander-verified]

// Seconds between two repeats of a rate-limited line.
const double kLogRepeatSeconds = 10.0;
// Seconds between two status lines of an active team.
const double kStatusSeconds = 60.0;
// Most candidate ids listed on a pick line.
const int kListedCandidates = 24;

enum Tool { kArtillery, kUav, kSupplyDrop, kVehicleDrop, kToolCount };
enum PostResult { kPassAi, kPassRetail, kRefused, kResultCount };

const char* const kToolNames[kToolCount] = { "artillery", "uav", "supply-drop", "vehicle-drop" };
const char* const kResultNames[kResultCount] = { "pass-ai", "pass-retail", "refused" };

/// What the round summary reports for one team.
struct TeamRound
{
    TeamRound()
        : used(false), holder(-1), holderIsBot(false), alive(-1), picks(0), lastSample(-1.0)
        , nextStatus(0.0), botSeconds(0.0), humanSeconds(0.0), emptySeconds(0.0)
        , noCandidateLogged(false), electionLogged(false), noWishLogged(false)
        , settleLogged(false), salvos(0), failedSalvos(0)
        , commanderOrders(0), squadOrders(0), kills(0), teamKills(0), noticesHidden(0)
        , noticesPassed(0), timeline()
    {
        std::memset(posts, 0, sizeof(posts));
        std::memset(postLimits, 0, sizeof(postLimits));
        std::memset(orderLimits, 0, sizeof(orderLimits));
        std::memset(&salvoLimit, 0, sizeof(salvoLimit));
    }

    bool         used;                // the team was active during the round
    int          holder;              // last observed seat holder, -1 none
    bool         holderIsBot;
    int          alive;               // seated bot: -1 unknown, 0 dead, 1 alive
    int          picks;
    double       lastSample;
    double       nextStatus;
    double       botSeconds;
    double       humanSeconds;
    double       emptySeconds;
    bool         noCandidateLogged;
    bool         electionLogged;
    bool         noWishLogged;        // "no wishing bot" has been logged for the free seat
    bool         settleLogged;
    unsigned int posts[kToolCount][kResultCount];
    unsigned int salvos;              // artillery salvos while the seated bot held the seat
    unsigned int failedSalvos;
    unsigned int commanderOrders;     // orders while the seated bot held the seat
    unsigned int squadOrders;
    unsigned int kills;               // enemies killed with the seated bot as attacker
    unsigned int teamKills;
    unsigned int noticesHidden;       // seat changes kept from the strategic AI
    unsigned int noticesPassed;
    openbf2botcmdlog::Limit postLimits[kToolCount][kResultCount];
    openbf2botcmdlog::Limit orderLimits[2];
    openbf2botcmdlog::Limit salvoLimit;
    std::vector<std::pair<double, int> > timeline;   // (round time, new holder)
};

TeamRound   g_round[OpenBf2AiBotCommanderState::kTeamCount];
double      g_roundStart = -1.0;
const char* g_applyReason = "human-apply";

/// Updates the time and tick that every line carries.
void refreshClock(OpenBf2AiBotCommanderState& state)
{
    const double now = g_system->getExactTime();
    if (g_roundStart < 0.0)
        g_roundStart = now;
    state.roundTime = now - g_roundStart;
    state.tick = static_cast<unsigned int>(WorldPref::getTickCount());
}

/// The state block while the team's policy is on or its bot still holds the seat, else null.
OpenBf2AiBotCommanderState* logState(int team)
{
    OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    if (!state || team < 1 || team > OpenBf2AiBotCommanderState::kTeamCount || !squadManager
        || (!isEnabled(team) && state->seatedBotOf(team) == -1))
        return 0;
    refreshClock(*state);
    g_round[team - 1].used = true;
    return state;
}

/// Writes a seat line when the holder differs from the last one logged.
void noteSeat(OpenBf2AiBotCommanderState& state, int team, const char* reason)
{
    TeamRound& round = g_round[team - 1];
    const int commander = squads()->getCommander(team);
    if (commander == round.holder)
        return;
    const bool bot = isBotPlayer(commander);
    openbf2botcmdlog::write(&state, "eng", "seat team=%d old=%d new=%d newIsBot=%d reason=%s",
                            team, round.holder, commander, bot ? 1 : 0, reason);
    round.holder = commander;
    round.holderIsBot = bot;
    round.alive = -1;
    round.timeline.push_back(std::make_pair(state.roundTime, commander));
}

/// Logs a seat change that this policy did not make.
void observeSeat(OpenBf2AiBotCommanderState& state, int team)
{
    const TeamRound& round = g_round[team - 1];
    const int commander = squads()->getCommander(team);
    if (commander == round.holder)
        return;
    const char* reason = isBotPlayer(commander) ? "other-bot-seated-by-game" : "human-seated-by-game";
    if (commander == -1)
    {
        world::IPlayer* const old = findPlayer(round.holder);
        if (round.holderIsBot)
            reason = !old ? "bot-left" : old->getTeam() != team ? "bot-changed-team"
                                                                : "bot-cleared-by-game";
        else
            reason = !old ? "human-left" : old->getTeam() != team ? "human-changed-team"
                                                                  : "human-resigned-or-cleared";
    }
    noteSeat(state, team, reason);
}

/// Seat time, death and respawn of the seated bot, and the periodic status line.
void sampleTeam(OpenBf2AiBotCommanderState& state, int team)
{
    TeamRound& round = g_round[team - 1];
    const int commander = squads()->getCommander(team);
    if (round.lastSample >= 0.0 && state.roundTime > round.lastSample)
    {
        const double step = state.roundTime - round.lastSample;
        if (commander == -1)
            round.emptySeconds += step;
        else if (round.holderIsBot)
            round.botSeconds += step;
        else
            round.humanSeconds += step;
    }
    round.lastSample = state.roundTime;

    world::IPlayer* const player = findPlayer(commander);
    if (player && player->getIsAIPlayer())
    {
        const int alive = player->getIsAlive() ? 1 : 0;
        if (round.alive != -1 && alive != round.alive)
            openbf2botcmdlog::write(&state, "eng", "commander-bot team=%d player=%d %s", team,
                                    commander, alive ? "spawned" : "died");
        round.alive = alive;
    }

    if (state.roundTime >= round.nextStatus)
    {
        round.nextStatus = state.roundTime + kStatusSeconds;
        openbf2botcmdlog::write(&state, "eng", "status team=%d commander=%d isBot=%d alive=%d "
                                "squadLeader=%d seated=%d", team, commander,
                                player && player->getIsAIPlayer() ? 1 : 0,
                                player && player->getIsAlive() ? 1 : 0,
                                player && player->getIsSquadLeader() ? 1 : 0,
                                state.seatedBotOf(team));
    }
}

/// True when the seated bot holds the team's commander seat now.
bool isSeatedBotCommanding(const OpenBf2AiBotCommanderState& state, int team)
{
    const int seated = state.seatedBotOf(team);
    return seated != -1 && squads()->getCommander(team) == seated;
}

// ---------------------------------------------------------------------------------------------

/// True while a commander application of the team waits for its election.
bool isElectionPending(int team)
{
    const Team* const entry = static_cast<SquadManager*>(squads())->getTeam(team);
    return entry && (entry->m_commanderManager.m_proposedCommander >= 0
                     || !entry->m_commanderManager.m_applicants.empty());
}

/// Picks a bot for the seat: any bot of the team, one that leads no squad when there is one.
int pickBot(OpenBf2AiBotCommanderState& state, int team)
{
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers(team);
    int first = -1;
    int leader = -1;
    int bots = 0, humans = 0, leaders = 0;                // [TEMP] pick line
    std::string listed;                                   // [TEMP] pick line
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        world::IPlayer* const player = *it;
        if (!player || player->getTeam() != team)
            continue;
        if (!player->getIsAIPlayer() || player->getId() == kLocalPlayerId)
        {
            ++humans;
            continue;
        }
        const bool leads = player->getIsSquadLeader();
        if (bots < kListedCandidates)
        {
            char entry[16];
            std::snprintf(entry, sizeof(entry), "%s%d%s", bots ? "," : "", player->getId(),
                          leads ? "L" : "");
            listed += entry;
        }
        ++bots;
        if (leads)
        {
            ++leaders;
            if (leader == -1)
                leader = player->getId();
        }
        else if (first == -1)
            first = player->getId();
    }
    const int chosen = first != -1 ? first : leader;

    TeamRound& round = g_round[team - 1];
    if (chosen != -1)
    {
        round.noCandidateLogged = false;
        openbf2botcmdlog::write(&state, "eng", "pick team=%d chosen=%d why=%s bots=%d leaders=%d "
                                "others=%d candidates=[%s%s] (L = squad leader)", team, chosen,
                                first != -1 ? "first-bot-that-leads-no-squad"
                                            : "every-bot-leads-a-squad",
                                bots, leaders, humans, listed.c_str(),
                                bots > kListedCandidates ? ",..." : "");
    }
    else if (!round.noCandidateLogged)
    {
        round.noCandidateLogged = true;
        openbf2botcmdlog::write(&state, "eng", "pick team=%d chosen=-1 why=no-bot-on-team others=%d",
                                team, humans);
    }
    return chosen;
}

// ---------------------------------------------------------------------------------------------
// [CHOSEN, not recovered] The commander wish. The bot profile side tells through
// IOpenBf2BotCommanderWish which bots want the seat. Wishing bots of a team go first; one of them is
// drawn with a weight that grows a little with rank. Without that provider nothing here changes the
// pick. Bots are never moved between teams.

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

/// True during the first seconds of a round while a provider is connected: the bots join one after
/// another, and a draw should see all of them.
bool isWishSettling(OpenBf2AiBotCommanderState& state, int team)
{
    const int seconds = openBf2BotCommanderWishSettings().settleSeconds;
    if (seconds <= 0 || !wishProvider() || g_wishRoundStart < 0.0
        || g_system->getExactTime() - g_wishRoundStart >= seconds)
        return false;
    TeamRound& round = g_round[team - 1];
    if (!round.settleLogged)
    {
        round.settleLogged = true;
        openbf2botcmdlog::write(&state, "eng", "wish-settle team=%d seconds=%d", team, seconds);
    }
    return true;
}

struct WishCandidate
{
    int         playerId;
    int         rank;
    long long   weight;
    bool        leadsSquad;
    std::string name;
};

/// The bots of the team that want the seat, with their draw weights.
std::vector<WishCandidate> wishingBots(int team)
{
    std::vector<WishCandidate> result;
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
            || player->getId() == kLocalPlayerId || !provider->botWantsCommander(player->getId()))
            continue;
        const world::PlayerScoreData* const score = player->getScoreData();
        WishCandidate candidate;
        candidate.playerId = player->getId();
        candidate.rank = score && score->m_rank > 0 ? score->m_rank : 0;   // -1 = no rank
        candidate.weight = base + perRank * candidate.rank;
        // Every wishing bot keeps a chance, also with a zero base weight and rank 0.
        if (candidate.weight < 1)
            candidate.weight = 1;
        if (candidate.weight > kMaxWeight)
            candidate.weight = kMaxWeight;
        candidate.leadsSquad = player->getIsSquadLeader();
        candidate.name = player->getName();
        result.push_back(candidate);
    }
    return result;
}

/// Weighted draw among the candidates (not empty). Uses its own generator, so the game's random
/// sequence is not touched.
int drawWishingBot(OpenBf2AiBotCommanderState& state, int team,
                   const std::vector<WishCandidate>& candidates, const char* trigger)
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

    // [TEMP] botcmd log
    for (std::size_t i = 0; i < candidates.size(); ++i)
        openbf2botcmdlog::write(&state, "eng", "wish-candidate team=%d player=%d rank=%d weight=%lld "
                                "chance=%.3f squadLeader=%d name='%s'", team, candidates[i].playerId,
                                candidates[i].rank, candidates[i].weight,
                                static_cast<double>(candidates[i].weight) / total,
                                candidates[i].leadsSquad ? 1 : 0, candidates[i].name.c_str());
    openbf2botcmdlog::write(&state, "eng", "wish-draw team=%d trigger=%s candidates=%u total=%lld "
                            "draw=%lld picked=%d rank=%d name='%s'", team, trigger,
                            static_cast<unsigned int>(candidates.size()), total, draw,
                            candidates[picked].playerId, candidates[picked].rank,
                            candidates[picked].name.c_str());
    return candidates[picked].playerId;
}

/// The bot for a free seat, or -1 for none: a draw among the wishing bots, else what the noWish
/// setting says.
int chooseBot(OpenBf2AiBotCommanderState& state, int team)
{
    const std::vector<WishCandidate> wishing = wishingBots(team);
    if (!wishing.empty())
        return drawWishingBot(state, team, wishing, "seat-free");

    const bool leaveFree = OpenBf2BotCommanderWishSettings::forTeam(
                               openBf2BotCommanderWishSettings().noWish, team) != 0;
    TeamRound& round = g_round[team - 1];
    if (!round.noWishLogged && (leaveFree || wishProvider()))
    {
        round.noWishLogged = true;
        openbf2botcmdlog::write(&state, "eng", "wish-none team=%d provider=%d fallback=%s", team,
                                wishProvider() ? 1 : 0, leaveFree ? "seat-left-free"
                                                                  : "current-pick-rule");
    }
    return leaveFree ? -1 : pickBot(state, team);
}

/// Seats the bot on the free seat. Returns false when the game refused it.
bool seatBot(OpenBf2AiBotCommanderState& state, int team, int bot, const char* reason)
{
    squads()->setCommander(team, bot);
    if (squads()->getCommander(team) != bot)
        return false;
    // Published only now, so the squad removal inside setCommander runs as retail does.
    state.seatedBot[team - 1] = bot;
    TeamRound& round = g_round[team - 1];
    ++round.picks;
    round.noWishLogged = false;
    noteSeat(state, team, reason);
    return true;
}

/// Our seated bot does not want the seat, but another bot of the team does: that one takes over.
/// A bot that wants the seat is never replaced.
void replaceByWishingBot(OpenBf2AiBotCommanderState& state, int team)
{
    IOpenBf2BotCommanderWish* const provider = wishProvider();
    if (!provider || !openBf2BotCommanderWishSettings().replaces || isWishSettling(state, team))
        return;
    const double now = g_system->getExactTime();
    if (now < g_nextWishCheck[team - 1])
        return;
    g_nextWishCheck[team - 1] = now + kWishCheckSeconds;
    const int old = state.seatedBot[team - 1];
    if (old == -1 || provider->botWantsCommander(old))
        return;
    const std::vector<WishCandidate> wishing = wishingBots(team);
    if (wishing.empty())
        return;
    const int bot = drawWishingBot(state, team, wishing, "replace-non-wishing");
    openbf2botcmdlog::write(&state, "eng", "wish-replace team=%d old=%d new=%d", team, old, bot);
    // The same steps as a human takeover; the AIDLL then puts the old bot back into a squad.
    squads()->setCommander(team, -1);
    state.seatedBot[team - 1] = -1;
    seatBot(state, team, bot, "wish-replace");
}

void updateTeam(OpenBf2AiBotCommanderState& state, int team)
{
    int& seated = state.seatedBot[team - 1];
    int commander = squads()->getCommander(team);
    TeamRound& round = g_round[team - 1];

    state.active[team - 1] = isEnabled(team) || seated != -1;
    const bool logging = logState(team) != 0;
    if (logging)
        observeSeat(state, team);
    else
        round.holder = -1;

    if (seated != -1 && commander != seated)
        seated = -1;

    if (!isEnabled(team))
    {
        g_electionWaitStart[team - 1] = -1.0;
        if (seated != -1)
        {
            const int old = seated;
            seated = -1;
            squads()->setCommander(team, -1);
            openbf2botcmdlog::write(&state, "eng", "stand-down team=%d player=%d", team, old);
            noteSeat(state, team, "switch-off-or-not-coop");
        }
        state.active[team - 1] = false;
        return;
    }
    state.active[team - 1] = true;
    sampleTeam(state, team);

    if (commander != -1)
    {
        g_electionWaitStart[team - 1] = -1.0;
        if (seated != commander && isBotPlayer(commander))
        {
            seated = commander;
            openbf2botcmdlog::write(&state, "eng", "adopt team=%d player=%d: a bot already held the "
                                    "seat", team, commander);
        }
        if (seated == commander)
            replaceByWishingBot(state, team);
        return;
    }

    // A human application that is already being voted on goes first.
    if (isElectionPending(team))
    {
        const double now = g_system->getExactTime();
        if (g_electionWaitStart[team - 1] < 0.0)
        {
            g_electionWaitStart[team - 1] = now;
            round.electionLogged = false;
            openbf2botcmdlog::write(&state, "eng", "election-wait team=%d start", team);
        }
        if (now - g_electionWaitStart[team - 1] < kElectionWaitSeconds)
            return;
        if (!round.electionLogged)
        {
            round.electionLogged = true;
            openbf2botcmdlog::write(&state, "eng", "election-wait team=%d timed out", team);
        }
    }
    else
        g_electionWaitStart[team - 1] = -1.0;

    if (isWishSettling(state, team))
        return;
    const int bot = chooseBot(state, team);
    if (bot == -1)
        return;
    seatBot(state, team, bot, round.picks == 0 ? "round-start-pick" : "re-pick");
}

/// [TEMP] Counts and logs one commander tool event that reached the sender check.
void notePost(OpenBf2AiBotCommanderState& state, int team, Tool tool, PostResult result,
              int connectionId, int commander)
{
    TeamRound& round = g_round[team - 1];
    ++round.posts[tool][result];
    openbf2botcmdlog::Limit& limit = round.postLimits[tool][result];
    if (!limit.allow(state.roundTime, kLogRepeatSeconds))
        return;
    openbf2botcmdlog::write(&state, "eng", "sender-check team=%d tool=%s result=%s connection=%d "
                            "commander=%d commanderIsBot=%d count=%u suppressed=%u", team,
                            kToolNames[tool], kResultNames[result], connectionId, commander,
                            isBotPlayer(commander) ? 1 : 0, round.posts[tool][result], limit.take());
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
bool sendRadio(OpenBf2AiBotCommanderState& state, int team, int squadId, world::IPlayer* leader,
               const char* kind, const std::string& message)
{
    world::IPlayer* const bot = findPlayer(state.seatedBotOf(team));
    if (!bot)
        return false;
    refreshClock(state);
    // The relay would drop it (playerMessageEvent / filterMessage) after charging the allowance.
    const bool dropped = isDown(bot) && !isDown(leader);
    if (!dropped)
        game->radioMessageFromPlayer(TCPlayer, message, static_cast<unsigned int>(bot->getId()),
                                     static_cast<unsigned int>(leader->getId()), false, true);
    openbf2botcmdlog::write(&state, "eng", "radio team=%d squad=%d kind=%s message=%s from=%d "
                            "to=%d result=%s spamFlags=%d", team, squadId, kind, message.c_str(),
                            bot->getId(), leader->getId(),
                            dropped ? "not-sent-commander-down" : "sent",
                            bot->getRadioSpamFlagCount());
    return !dropped;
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
    if (!sendRadio(*state, team, squadId, leader, "order", message))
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
    if (sendRadio(*state, team, squadId, leader, "reply", message))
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

bool hidesSeatChangeFromAi(int team, world::IPlayer* player, const char* change)
{
    const bool hidden = player && player->getIsAIPlayer() && isEnabled(team);
    OpenBf2AiBotCommanderState* const state = player ? logState(team) : 0;
    if (state)
    {
        ++(hidden ? g_round[team - 1].noticesHidden : g_round[team - 1].noticesPassed);
        openbf2botcmdlog::write(state, "eng", "ai-notice team=%d change=%s player=%d isBot=%d %s",
                                team, change, player->getId(), player->getIsAIPlayer() ? 1 : 0,
                                hidden ? "hidden-from-AI" : "passed-to-AI");
    }
    return hidden;
}

bool allowsAiCommanderPost(int team, int connectionId, const char* tool)
{
    if (!squadManager || !isEnabled(team))
        return false;
    const int commander = squads()->getCommander(team);
    const bool passAi = connectionId == kServerConnectionId
        && (commander == -1 || isBotPlayer(commander));

    OpenBf2AiBotCommanderState* const state = logState(team);
    if (state)
    {
        const Tool kind = std::strcmp(tool, "artillery") == 0 ? kArtillery
            : std::strcmp(tool, "uav") == 0 ? kUav
            : std::strcmp(tool, "supply drop") == 0 ? kSupplyDrop : kVehicleDrop;
        // The retail comparison of the four events, repeated here to name the outcome.
        const bool retail = commander == static_cast<int>(static_cast<unsigned char>(connectionId));
        notePost(*state, team, kind, passAi ? kPassAi : retail ? kPassRetail : kRefused,
                 connectionId, commander);
    }
    return passAi;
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
    if (logState(team))
    {
        observeSeat(*state, team);
        openbf2botcmdlog::write(state, "eng", "takeover team=%d human=%d from-bot=%d via=%s", team,
                                applicantId, commander, g_applyReason);
    }
    squads()->setCommander(team, -1);
    state->seatedBot[team - 1] = -1;
    squads()->setCommander(team, applicantId);
    noteSeat(*state, team, g_applyReason);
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
    if (OpenBf2AiBotCommanderState* const state = logState(team))
        openbf2botcmdlog::write(state, "eng", "mutiny team=%d caster=%d against-bot=%d: handled as "
                                "an application, no vote", team, casterId, targetId);
    g_applyReason = "human-mutiny";
    squads()->applyForCommander(team, casterId);
    g_applyReason = "human-apply";
    if (OpenBf2AiBotCommanderState* const state = logState(team))
        openbf2botcmdlog::write(state, "eng", "mutiny-result team=%d caster=%d commander=%d "
                                "seated=%d reapplyWait=%.1f", team, casterId,
                                squads()->getCommander(team),
                                squads()->getCommander(team) == casterId ? 1 : 0,
                                caster->getCommanderReapplyWaitTime());
    return true;
}

bool refusesSquadJoin(int team, world::IPlayer* player)
{
    OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    const bool refused = state && player && player->getIsCommander()
        && state->seatedBotOf(team) == player->getId();
    if (refused && logState(team))
        openbf2botcmdlog::write(state, "eng", "squad-join-refused team=%d player=%d: the seated bot "
                                "stays out of engine squads", team, player->getId());
    return refused;
}

void update()
{
    OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    if (!state || !squadManager || !world::playerManager)
        return;
    state->log = templog::enabled();
    refreshClock(*state);
    if (g_wishRoundStart < 0.0)
        g_wishRoundStart = g_system->getExactTime();
    for (int team = 1; team <= OpenBf2AiBotCommanderState::kTeamCount; ++team)
        updateTeam(*state, team);
}

void noteArtilleryFire(int team, bool fired)
{
    OpenBf2AiBotCommanderState* const state = logState(team);
    if (!state || !isSeatedBotCommanding(*state, team))
        return;
    TeamRound& round = g_round[team - 1];
    ++(fired ? round.salvos : round.failedSalvos);
    if (round.salvoLimit.allow(state->roundTime, kLogRepeatSeconds))
        openbf2botcmdlog::write(state, "eng", "artillery-salvo team=%d fired=%d commander=%d "
                                "salvos=%u failed=%u suppressed=%u", team, fired ? 1 : 0,
                                state->seatedBotOf(team), round.salvos, round.failedSalvos,
                                round.salvoLimit.take());
}

void noteSquadOrder(int team, int squadId, bool commanderOrder)
{
    OpenBf2AiBotCommanderState* const state = logState(team);
    if (!state || !isSeatedBotCommanding(*state, team))
        return;
    TeamRound& round = g_round[team - 1];
    const unsigned int count = ++(commanderOrder ? round.commanderOrders : round.squadOrders);
    openbf2botcmdlog::Limit& limit = round.orderLimits[commanderOrder ? 1 : 0];
    if (limit.allow(state->roundTime, kLogRepeatSeconds))
        openbf2botcmdlog::write(state, "eng", "order team=%d squad=%d kind=%s commander=%d count=%u "
                                "suppressed=%u", team, squadId,
                                commanderOrder ? "commander" : "squad", state->seatedBotOf(team),
                                count, limit.take());
}

void noteKill(world::IPlayer* attacker, world::IPlayer* victim, world::IObject* weapon)
{
    if (!attacker || !victim || attacker == victim)
        return;
    const int team = attacker->getTeam();
    OpenBf2AiBotCommanderState* const state = logState(team);
    if (!state || state->seatedBotOf(team) != attacker->getId())
        return;
    const bool teamKill = victim->getTeam() == team;
    TeamRound& round = g_round[team - 1];
    ++(teamKill ? round.teamKills : round.kills);
    const std::string name = weapon && weapon->getTemplate() ? weapon->getTemplate()->getName()
                                                             : std::string("-");
    openbf2botcmdlog::write(state, "eng", "kill team=%d commander=%d victim=%d teamkill=%d "
                            "weapon=%s", team, attacker->getId(), victim->getId(),
                            teamKill ? 1 : 0, name.c_str());
}

void roundEnd(const char* why)
{
    g_wishRoundStart = -1.0;                // policy state: keep when the [TEMP] log is retired
    OpenBf2AiBotCommanderState* const state = openBf2AiBotCommanderState();
    if (!state || !squadManager)
        return;
    bool any = false;
    for (int team = 1; team <= OpenBf2AiBotCommanderState::kTeamCount; ++team)
    {
        TeamRound& round = g_round[team - 1];
        if (round.used)
        {
            any = true;
            refreshClock(*state);
            std::string timeline;
            for (std::size_t i = 0; i < round.timeline.size() && i < 40; ++i)
            {
                char entry[40];
                std::snprintf(entry, sizeof(entry), "%s%.0f:%d", i ? "," : "",
                              round.timeline[i].first, round.timeline[i].second);
                timeline += entry;
            }
            openbf2botcmdlog::write(state, "eng", "summary team=%d why=%s seatChanges=%u "
                                    "timeline=[%s%s] botSeconds=%.0f humanSeconds=%.0f "
                                    "emptySeconds=%.0f", team, why,
                                    static_cast<unsigned int>(round.timeline.size()),
                                    timeline.c_str(), round.timeline.size() > 40 ? ",..." : "",
                                    round.botSeconds, round.humanSeconds, round.emptySeconds);
            for (int tool = 0; tool < kToolCount; ++tool)
                openbf2botcmdlog::write(state, "eng", "summary-posts team=%d tool=%s pass-ai=%u "
                                        "pass-retail=%u refused=%u", team, kToolNames[tool],
                                        round.posts[tool][kPassAi], round.posts[tool][kPassRetail],
                                        round.posts[tool][kRefused]);
            world::IPlayer* const bot = findPlayer(state->seatedBotOf(team));
            world::PlayerScoreData* const score = bot ? bot->getScoreData() : 0;
            openbf2botcmdlog::write(state, "eng", "summary-bot team=%d seated=%d score=%d salvos=%u "
                                    "failedSalvos=%u commanderOrders=%u squadOrders=%u kills=%u "
                                    "teamKills=%u aiNoticesHidden=%u aiNoticesPassed=%u "
                                    "leaderGuardHits=%u squadLifts=%u", team,
                                    state->seatedBotOf(team), score ? score->m_score : 0,
                                    round.salvos, round.failedSalvos, round.commanderOrders,
                                    round.squadOrders, round.kills, round.teamKills,
                                    round.noticesHidden, round.noticesPassed,
                                    state->guardHits[team - 1], state->squadLifts[team - 1]);
        }
        round = TeamRound();
        state->guardHits[team - 1] = 0;
        state->squadLifts[team - 1] = 0;
    }
    if (any)
        ++state->round;
    g_roundStart = -1.0;
}

} // namespace botcommander
} // namespace hfe
} // namespace dice

#endif // DEDICATED
