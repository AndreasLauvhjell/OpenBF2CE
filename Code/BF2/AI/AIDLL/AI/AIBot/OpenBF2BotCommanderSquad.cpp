// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.botCommander, AIDLL side. See
// OpenBF2BotCommanderSquad.h. The engine side is Game/GameServer/AiBotCommander.cpp.

#include "OpenBF2BotCommanderSquad.h"

#include <cstddef>
#include <string>

#include "BotMain.h"
#include "BotSquad.h"
#include "SquadCoordinator.h"
#include "SquadManager.h"
#include "SquadMember.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../../../AIInterface/OpenBF2AiBotCommanderLog.h"   // [TEMP] botcmd log
#include "../../../AIInterface/OpenBF2AiBotCommanderState.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"
#include "../../../AIInterface/BFKnowledge/BFSquad.h"
#include "../../../../Core/ClassManager.h"

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {
namespace openbf2botcmd {
namespace {

// Squad updates between two attempts to find the engine's block while it is not published.
const int kLookupInterval = 30;
// Game-time seconds between two passes over the held members.
const double kPassSeconds = 1.0;

struct Held
{
    int side;       // one-based
    int playerId;
};

std::vector<Held> g_held;
OpenBf2AiBotCommanderState* g_state = 0;
int    g_lookupCountdown = 0;
int    g_lastSeated[OpenBf2AiBotCommanderState::kTeamCount] = { -1, -1 };
double g_nextPass = 0.0;

OpenBf2AiBotCommanderState* state(bool lookNow)
{
    if (!g_state && classManager && (lookNow || --g_lookupCountdown <= 0))
    {
        g_lookupCountdown = kLookupInterval;
        g_state = static_cast<OpenBf2AiBotCommanderState*>(
            classManager->getSimpleSingleton(std::string(kOpenBf2AiBotCommanderStateName)));
    }
    return g_state;
}

// [TEMP] The botcmd test log, AIDLL side. [RETIRE-WHEN: bot-commander-verified]
// Name of the code path that is changing squads, for the log lines. The outermost PathScope wins.
const char* const kDefaultPath = "squad-update";
const char* g_path = kDefaultPath;
// Rate limits of the lines that can repeat every pass or every squad change (per side).
openbf2botcmdlog::Limit g_guardLimit[OpenBf2AiBotCommanderState::kTeamCount];
openbf2botcmdlog::Limit g_noSquadLimit[OpenBf2AiBotCommanderState::kTeamCount];
openbf2botcmdlog::Limit g_rejoinLimit[OpenBf2AiBotCommanderState::kTeamCount];
// Seconds between two repeats of a rate-limited line.
const double kLogRepeatSeconds = 10.0;

bool logActive(int side)
{
    return g_state && g_state->isActive(side);
}

double logTime()
{
    return g_state ? g_state->roundTime : 0.0;
}

// [TEMP] One line per insert into or removal from an AI squad.
void logSquad(const char* what, int side, int playerId, SquadCoordinator* squad)
{
    if (!logActive(side))
        return;
    openbf2botcmdlog::write(g_state, "ai", "squad team=%d player=%d seated=%d path=%s what=\"%s\" "
                            "squad=%d members=%d leaderIndex=%d",
                            side, playerId, g_state->seatedBotOf(side), g_path, what,
                            squad ? squad->getSquadId() + 1 : 0,
                            squad ? squad->getNumberOfSquadMembers() : 0,
                            squad ? squad->getSquadLeaderIndex() : -1);
}

void guard(SquadCoordinator* squad, int side)
{
    if (squad->openBf2ClampLeaderIndex())
        noteLeaderGuard(side, squad->getSquadId() + 1, squad->getNumberOfSquadMembers());
}

int findHeld(int side, int playerId)
{
    for (std::size_t i = 0; i < g_held.size(); ++i)
        if (g_held[i].side == side && g_held[i].playerId == playerId)
            return static_cast<int>(i);
    return -1;
}

void remember(int side, int playerId)
{
    if (findHeld(side, playerId) >= 0)
        return;
    const Held held = { side, playerId };
    g_held.push_back(held);
}

void forget(int side, int playerId)
{
    const int index = findHeld(side, playerId);
    if (index >= 0)
        g_held.erase(g_held.begin() + index);
}

int squadCount()
{
    return static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)->getMaxNumberOfSquads() - 1;
}

IBFSquad* engineSquads()
{
    return static_cast<IBFSquad*>(CommonSingletonServer::m_iBFSquad);
}

IAIPlayer* aiPlayer(int playerId)
{
    return static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory)
        ->getPlayerFromId(playerId);
}

/// The bot behind a held player while it can still be a squad member of this side, else null.
Bot* activeBot(int side, int playerId)
{
    Bot* const bot = IBotManager::instance ? IBotManager::instance->getBotFromPlayerId(playerId) : 0;
    return (bot && !bot->isDeactivated() && bot->getSide() == side) ? bot : 0;
}

SquadCoordinator* squadOf(SquadManager& manager, int side, int playerId)
{
    for (int id = 1; id <= squadCount(); ++id)
    {
        SquadCoordinator* const squad = manager.getSquadFromId(id, side);
        int index = 0;
        if (squad->getSquadMember(playerId, index))
            return squad;
    }
    return 0;
}

/// A squad led, on both sides of the bridge, by a bot that is not held, with room for `limit`
/// members including the one in question.
bool isHost(SquadCoordinator* squad, int side, int playerId, bool alreadyMember)
{
    const int members = squad->getNumberOfSquadMembers();
    const int limit = static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)->getMaxNumberOfSquadMembers();
    if (members + (alreadyMember ? 0 : 1) > limit)
        return false;
    const int leaderIndex = squad->getSquadLeaderIndex();
    if (leaderIndex < 0 || leaderIndex >= members)
        return false;
    SquadMember* const leader = squad->getSquadMember(leaderIndex);
    if (!leader->isBot() || leader->getPlayerId() == playerId || isHeld(side, leader->getPlayerId()))
        return false;
    return engineSquads()->isSquadLeader(squad->getSquadId() + 1, leader->getPlayer());
}

SquadCoordinator* pickHost(SquadManager& manager, int side, int playerId)
{
    SquadCoordinator* best = 0;
    for (int id = 1; id <= squadCount(); ++id)
    {
        SquadCoordinator* const squad = manager.getSquadFromId(id, side);
        if (!isHost(squad, side, playerId, false))
            continue;
        if (!best || squad->getNumberOfSquadMembers() < best->getNumberOfSquadMembers())
            best = squad;
    }
    return best;
}

void unlink(SquadCoordinator* squad, int side, int playerId, const char* why)   // why may be null
{
    int index = 0;
    if (!squad->getSquadMember(playerId, index))
        return;
    // Unlinked, not destroyed: the bot keeps pointing at a live record until it is added again,
    // which is how the shipped engine-removal path leaves it too.
    squad->removeSquadMember(index);
    guard(squad, side);
    if (why)
        logSquad(why, side, playerId, squad);
}

void link(SquadCoordinator* squad, int side, int playerId, const char* why)
{
    IAIPlayer* const player = aiPlayer(playerId);
    if (!player)
        return;
    guard(squad, side);
    squad->addSquadMember(player);
    squad->updateSquadLeader();
    guard(squad, side);
    if (why)
        logSquad(why, side, playerId, squad);
}

/// Makes a held bot a member of an AI squad when it is in none.
/// @param previous Squad the bot was just lifted out of: going back there is not logged.
void place(SquadManager& manager, int side, int playerId, SquadCoordinator* previous = 0)
{
    if (!activeBot(side, playerId))
        return;
    remember(side, playerId);
    if (squadOf(manager, side, playerId))
        return;
    SquadCoordinator* squad = pickHost(manager, side, playerId);
    if (squad)
    {
        link(squad, side, playerId, squad == previous ? 0 : "added to a bot-led squad");
        return;
    }
    // Highest empty squad first, so the recovered add keeps filling from the front.
    for (int id = squadCount(); id >= 1; --id)
    {
        squad = manager.getSquadFromId(id, side);
        if (squad->getNumberOfSquadMembers() == 0)
        {
            link(squad, side, playerId, squad == previous ? 0 : "added alone to an empty squad");
            return;
        }
    }
    if (logActive(side) && g_noSquadLimit[side - 1].allow(logTime(), kLogRepeatSeconds))
        logSquad("found no AI squad", side, playerId, 0);
}

/// Keeps the seated bot in a usable squad.
void maintain(SquadManager& manager, int side, int playerId)
{
    SquadCoordinator* const current = squadOf(manager, side, playerId);
    if (!current)
    {
        place(manager, side, playerId);
        return;
    }
    guard(current, side);
    if (isHost(current, side, playerId, true))
        return;
    SquadCoordinator* const host = pickHost(manager, side, playerId);
    if (!host || host == current)
        return;
    unlink(current, side, playerId, "removed to move to a bot-led squad");
    link(host, side, playerId, "moved to a bot-led squad");
}

/// Puts a bot that left the seat back into an engine squad through the normal bot join.
void release(SquadManager& manager, int side, int playerId)
{
    Bot* const bot = activeBot(side, playerId);
    IAIPlayer* const player = aiPlayer(playerId);
    // The engine refuses a join while dead; wait for the respawn.
    if (!bot || !player || !player->getIsAlive() || player->isManDown())
    {
        place(manager, side, playerId);
        return;
    }
    SquadCoordinator* const current = squadOf(manager, side, playerId);
    if (current)
        unlink(current, side, playerId, 0);
    forget(side, playerId);

    int joined = 0;
    for (int id = 1; id <= squadCount() && !joined; ++id)
    {
        if (isHost(manager.getSquadFromId(id, side), side, playerId, false)
            && bot->getBotSquad()->joinSquad(id))
            joined = id;
    }
    if (!joined)
    {
        const int empty = engineSquads()->getNextEmptySquad(side);
        if (empty >= 1 && empty <= squadCount() && bot->getBotSquad()->joinSquad(empty))
            joined = empty;
    }
    if (!joined)
    {
        remember(side, playerId);
        if (logActive(side) && g_rejoinLimit[side - 1].allow(logTime(), kLogRepeatSeconds))
            logSquad("engine rejoin failed, stays AI-only", side, playerId, current);
        place(manager, side, playerId, current);
        return;
    }
    // The engine's join notification normally adds the member; this covers a silent join.
    if (!squadOf(manager, side, playerId))
        manager.playerJoinsSquad(playerId, joined, side);
    logSquad("rejoined an engine squad", side, playerId, manager.getSquadFromId(joined, side));
}

} // anonymous namespace

bool isHeld(int side, int playerId)
{
    return findHeld(side, playerId) >= 0
        || (g_state && g_state->seatedBotOf(side) == playerId);
}

void reset()
{
    g_held.clear();
    for (int team = 0; team < OpenBf2AiBotCommanderState::kTeamCount; ++team)
        g_lastSeated[team] = -1;
    g_nextPass = 0.0;
}

void tick(SquadManager& manager, double time)
{
    const OpenBf2AiBotCommanderState* const block = state(false);
    if (!block)
        return;
    bool changed = false;
    for (int team = 0; team < OpenBf2AiBotCommanderState::kTeamCount; ++team)
    {
        if (block->seatedBot[team] != g_lastSeated[team])
            changed = true;
        g_lastSeated[team] = block->seatedBot[team];
    }
    // The second test restarts the schedule when the game clock starts over.
    if (!changed && time < g_nextPass && time > g_nextPass - 2.0 * kPassSeconds)
        return;
    g_nextPass = time + kPassSeconds;

    for (int side = 1; side <= OpenBf2AiBotCommanderState::kTeamCount; ++side)
        if (block->seatedBotOf(side) != -1)
            remember(side, block->seatedBotOf(side));

    const std::vector<Held> held(g_held);
    for (std::size_t i = 0; i < held.size(); ++i)
    {
        const int side = held[i].side;
        const int playerId = held[i].playerId;
        const bool seated = block->seatedBotOf(side) == playerId;
        if (!activeBot(side, playerId))
        {
            SquadCoordinator* const current = squadOf(manager, side, playerId);
            if (current)
                unlink(current, side, playerId, "removed: bot gone or inactive");
            forget(side, playerId);
        }
        else if (seated)
            maintain(manager, side, playerId);
        else
            release(manager, side, playerId);
    }
}

bool interceptAdd(SquadManager& manager, int playerId, int side)
{
    state(true);
    if (!isHeld(side, playerId))
        return false;
    logSquad("engine squad join skipped for held bot", side, playerId, squadOf(manager, side, playerId));
    place(manager, side, playerId);
    return true;
}

bool forgetIfHeld(int side, int playerId)
{
    if (!isHeld(side, playerId))
        return false;
    forget(side, playerId);
    logSquad("record removed by the game", side, playerId, 0);
    return true;
}

void logPlayerCommanderFlag(int side, bool before, bool after)
{
    state(true);
    if (!logActive(side))
        return;
    openbf2botcmdlog::write(g_state, "ai", "sai-flag team=%d playerIsCommander %d -> %d seated=%d",
                            side, before ? 1 : 0, after ? 1 : 0, g_state->seatedBotOf(side));
}

void logStrategyChange(int side, unsigned int attacks, unsigned int defences, float aggression)
{
    state(true);
    if (!logActive(side))
        return;
    openbf2botcmdlog::write(g_state, "ai", "sai-strategy team=%d attacks=%u defences=%u aggression=%.2f "
                            "seated=%d", side, attacks, defences, aggression, g_state->seatedBotOf(side));
}

void logAiArtillery(int side, const char* why, float x, float z)
{
    state(true);
    if (!logActive(side))
        return;
    openbf2botcmdlog::write(g_state, "ai", "sai-artillery team=%d why=%s x=%.0f z=%.0f seated=%d",
                            side, why, x, z, g_state->seatedBotOf(side));
}

void noteLeaderGuard(int side, int squadId, int members)
{
    if (!logActive(side))
        return;
    ++g_state->guardHits[side - 1];
    openbf2botcmdlog::Limit& limit = g_guardLimit[side - 1];
    if (limit.allow(logTime(), kLogRepeatSeconds))
        openbf2botcmdlog::write(g_state, "ai", "leader-guard team=%d squad=%d members=%d path=%s "
                                "hits=%u suppressed=%u", side, squadId, members, g_path,
                                g_state->guardHits[side - 1], limit.take());
}

PathScope::PathScope(const char* path)
    : m_previous(g_path)
{
    if (g_path != kDefaultPath)
        return;
    g_path = path;
    for (std::size_t i = 0; i < g_held.size(); ++i)
        if (logActive(g_held[i].side))
            openbf2botcmdlog::write(g_state, "ai", "path-enter team=%d held=%d path=%s",
                                    g_held[i].side, g_held[i].playerId, path);
}

PathScope::~PathScope()
{
    g_path = m_previous;
}

LiftHeld::LiftHeld(SquadManager& manager, int side, SquadCoordinator* only, int except)
    : m_manager(manager)
    , m_side(side)
    , m_players()
    , m_squads()
{
    const std::vector<Held> held(g_held);
    for (std::size_t i = 0; i < held.size(); ++i)
    {
        if (held[i].side != side || held[i].playerId == except)
            continue;
        SquadCoordinator* const squad = squadOf(manager, side, held[i].playerId);
        if (!squad || (only && squad != only))
            continue;
        unlink(squad, side, held[i].playerId, 0);
        if (logActive(side))
            ++g_state->squadLifts[side - 1];
        m_players.push_back(held[i].playerId);
        m_squads.push_back(squad);
    }
}

LiftHeld::~LiftHeld()
{
    for (std::size_t i = 0; i < m_players.size(); ++i)
        if (isHeld(m_side, m_players[i]))
            place(m_manager, m_side, m_players[i], m_squads[i]);
}

bool isPolicyActive(int side)
{
    const OpenBf2AiBotCommanderState* const block = state(true);
    return block && block->isActive(side);
}

} // namespace openbf2botcmd
} // namespace ai
} // namespace hfe
} // namespace dice
