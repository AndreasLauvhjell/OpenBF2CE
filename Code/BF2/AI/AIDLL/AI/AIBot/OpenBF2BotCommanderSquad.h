// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.botCommander, AIDLL side. The bot that holds
// the commander seat is in no engine squad. Here it stays a member of an AIDLL squad, so that it
// keeps following orders from the strategic AI like the other bots. No retail image has this. While
// no bot is seated (the default), every function here does nothing.
//
// The commanding bot is added as an extra member of a squad that a bot leads, because orders go to
// engine squads and a squad without engine members gets none. When no such squad exists it sits
// alone in an empty coordinator. The recovered squad bodies run with such members taken out
// (LiftHeld), so their leader, size and split rules see only engine squad members.

#ifndef AI_AIDLL_AI_AIBOT_OPENBF2BOTCOMMANDERSQUAD_H
#define AI_AIDLL_AI_AIBOT_OPENBF2BOTCOMMANDERSQUAD_H

#include <vector>

namespace dice {
namespace hfe {
namespace ai {

class SquadCoordinator;
class SquadManager;

namespace openbf2botcmd {

/// True for a player that is squad member on the AI side only: the seated commander bot, or a bot
/// that left the seat and has not joined an engine squad yet. @param side One-based side.
bool isHeld(int side, int playerId);

/// True while the openbf2.sv.ai.botCommander policy is active for the one-based side.
bool isPolicyActive(int side);

/// Forgets all held members. Called when a SquadManager is built or destroyed.
void reset();

/// Places, moves and releases held members. Called from SquadManager::update with the game time.
void tick(SquadManager& manager, double time);

/// Replaces the recovered add for a held player.
/// @return True when the player has been handled and no engine squad may be joined.
bool interceptAdd(SquadManager& manager, int playerId, int side);

/// Called when a member record is about to be removed. A held player is forgotten.
/// @return True when the player was held, so there is no engine squad to leave.
bool forgetIfHeld(int side, int playerId);

/// [TEMP] Logs a change of the strategic AI's "a player commands this side" flag.
void logPlayerCommanderFlag(int side, bool before, bool after);

/// [TEMP] Logs that the strategic AI of an active side switched to another strategy.
void logStrategyChange(int side, unsigned int attacks, unsigned int defences, float aggression);

/// [TEMP] Logs that the strategic AI of an active side asked the engine for artillery.
void logAiArtillery(int side, const char* why, float x, float z);

/// [TEMP] Counts and logs that the leader-index guard changed a squad's index.
void noteLeaderGuard(int side, int squadId, int members);

/// [TEMP] Names the code path of the squad calls made during its lifetime, for the log.
/// [RETIRE-WHEN: bot-commander-verified]
class PathScope
{
public:
    explicit PathScope(const char* path);
    ~PathScope();

private:
    PathScope(const PathScope&);
    PathScope& operator=(const PathScope&);

    const char* m_previous;
};

/// Takes held members out of their squads for the lifetime of the object and puts them back after.
class LiftHeld
{
public:
    /// @param side One-based side.
    /// @param only Squad to clear, or null for every squad of the side.
    /// @param except Player that is left where it is.
    LiftHeld(SquadManager& manager, int side, SquadCoordinator* only, int except);
    ~LiftHeld();

private:
    LiftHeld(const LiftHeld&);
    LiftHeld& operator=(const LiftHeld&);

    SquadManager& m_manager;
    int m_side;
    std::vector<int> m_players;
    std::vector<SquadCoordinator*> m_squads;   // [TEMP] where each lifted player was, for the log
};

} // namespace openbf2botcmd
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOT_OPENBF2BOTCOMMANDERSQUAD_H
