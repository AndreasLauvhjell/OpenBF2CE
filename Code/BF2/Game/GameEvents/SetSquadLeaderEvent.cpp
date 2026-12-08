#include "SetSquadLeaderEvent.h"

#include "../../Core/IBase.h"
#include "../GameLogic/SquadManager/ISquadManager.h" // typed SquadManager dispatch
#include "../Objects/IPlayer.h"                      // getIsAIPlayer / getTeam / getSquadId
#include "../../Scene/Object/PlayerManager.h"       // getPlayerFromId

namespace dice {
namespace hfe {

extern IBase* squadManager;                      // ds:0x8ACBFA4 - Core/Globals.cpp (IBase*, no layout)

namespace {
// [CHOSEN, not recovered] Clears the leader flag of every other player of the team's squad before
// the client installs the new leader. The client's squad copy does not know the old leader, so
// retail only flags the new one; the old leader's flag has no net-update bit of its own and is
// cleared only with his next masked change (28 s in 003 run 20261208-215812). Until then the squad
// shows two leaders and the squad list paints only one of them.
void clearOtherLeaderFlags(int team, int squad, int newLeaderId)
{
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers(team);
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        world::IPlayer* const player = *it;
        if (player && player->getId() != newLeaderId && player->getSquadId() == squad
            && player->getIsSquadLeader())
            player->setIsSquadLeader(false);
    }
}

// .rodata dword GESetSquadLeader (0x888A684) = 28.
const int GESetSquadLeader = 28;

// [INFERRED] The squad setter's final flag suppresses broadcast. Client execution
// suppresses an echo; server execution broadcasts the authoritative change.

// [CHOSEN, not recovered] A human may take the lead of its OWN squad from an AI leader.
// Retail (BF2.exe ded FUN_0053BBB0 / ELF 0x0807B630) refuses it, although the server itself asks the
// human "become squad leader?" (HUD event 36, Squad::addToSquad) exactly when the leader is an AI player.
// A human leader is never replaced, and nobody can take a squad of another team or squad.
bool humanMayTakeLeadFromAi(int senderId, int team, int squad, int leaderId)
{
    world::IPlayer* const sender = world::playerManager->getPlayerFromId(senderId);
    world::IPlayer* const leader = world::playerManager->getPlayerFromId(leaderId);
    return sender && leader
        && !sender->getIsAIPlayer() && leader->getIsAIPlayer()
        && sender->getTeam() == team && sender->getSquadId() == squad
        && leader->getTeam() == team && leader->getSquadId() == squad;
}
} // namespace

int SetSquadLeaderEvent::getType() const
{
    return GESetSquadLeader;
}

// executeClient - 0x807B5E0, 77 B. Apply the server's decision locally, suppressing the echo.
// Argument order taken from the raw pushes at 0x807B60D..0x807B628 - see the header's warning.
void SetSquadLeaderEvent::executeClient()
{
    clearOtherLeaderFlags(m_team, m_squadId, m_playerId);   // [CHOSEN, not recovered]
    if (squadManager)
        static_cast<ISquadManager*>(squadManager)->setSquadLeader(
            m_team, m_squadId, m_playerId, true);                                      // +0x38
}

// Requests leadership for the sending connection, ignoring the packet's player ID.
// Allows an absent leader or a leader matching either the full connection ID or its low byte.
// Returns true even when the request is ignored or the squad manager is absent.
bool SetSquadLeaderEvent::executeServer(int connectionId)
{
    if (!squadManager)
        return true;

    const int leader = static_cast<ISquadManager*>(squadManager)->getSquadLeader(
        m_team, m_squadId);                                                        // +0x3C

    const bool allowed = (leader == -1)
                      || (leader == connectionId)
                      || (leader == static_cast<unsigned char>(connectionId))   // byte-truncated, see above
                      || humanMayTakeLeadFromAi(connectionId, m_team, m_squadId, leader);   // [CHOSEN]

    if (allowed)
        static_cast<ISquadManager*>(squadManager)->setSquadLeader(
            m_team, m_squadId, connectionId, false);                           // +0x38

    return true;
}

} // namespace hfe
} // namespace dice
