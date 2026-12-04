// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.botCommander policy. In gpm_coop a bot
// holds a team's commander seat, so the server accepts the commander tools that the strategic AI
// posts, while the strategic AI keeps commanding. A human who applies (or starts a mutiny against
// the bot) takes the seat at once. Bots that want the seat are drawn first
// (AI/AIInterface/OpenBF2BotCommanderWish.h). No retail image has any of this. With the switch off
// (default), and in the client images, every function here answers "do what retail does".
// See META notes ai-console-switches.md.

#ifndef GAME_GAMESERVER_AIBOTCOMMANDER_H
#define GAME_GAMESERVER_AIBOTCOMMANDER_H

namespace dice {
namespace hfe {

namespace world { class IPlayer; class IObject; }
struct SquadOrder;

namespace botcommander {

#if DEDICATED

/// True while the switch is on for the one-based team and the game mode is gpm_coop.
bool isEnabled(int team);

/// True when a commander seat change must not reach the strategic AI: the switch is on and the
/// player who takes or leaves the seat is a bot. The strategic AI then keeps commanding.
/// @param player The player taking or leaving the seat; may be null (answers false).
/// @param change "accept" or "resign", for the [TEMP] log.
bool hidesSeatChangeFromAi(int team, world::IPlayer* player, const char* change);

/// True when a commander tool event posted by the server itself (connection id -1) must pass the
/// sender check: the switch is on and the team's commander seat is empty or held by a bot. Events
/// from network connections are never affected.
bool allowsAiCommanderPost(int team, int connectionId, const char* tool);

/// Called for a commander application that retail would queue. When a bot holds the seat and the
/// applicant is a human of that team, the bot resigns and the human is seated.
/// @return True when the application has been consumed.
bool takeOverFromBot(int team, int applicantId);

/// Called for a new mutiny issue, before the vote manager counts the possible voters (a lone human
/// would be refused there). A mutiny by a human against a bot commander becomes a commander
/// application.
/// @return True when the vote must not be started.
bool takeOverByMutiny(int casterId, int targetId);

/// True for the bot this policy has seated: it may not join an engine squad while it commands.
bool refusesSquadJoin(int team, world::IPlayer* player);

/// A squad got an order from the commander seat. When our bot holds the seat and a human leads the
/// squad, sends that leader the radio message a human commander's client would send.
void radioSquadOrder(int team, int squadId, const SquadOrder& order);

/// The strategic AI answers a squad's request (accept, deny, unavailable). When our bot holds the
/// seat, the answer goes to a human squad leader as the commander's radio message.
/// @param message Retail radio message name, for example "supply_deny".
/// @return True when our bot holds the seat, so the caller skips the server-local voice line.
bool radioRequestReply(int team, int squadId, const char* message);

/// Runs once per playing tick: seats a bot where the seat is free, and stands our bot down when the
/// switch goes off.
void update();

// [TEMP] Observers of the botcmd test log (AI/AIInterface/OpenBF2AiBotCommanderLog.h). They change
// no game state and do nothing for a team whose policy is not active.
// [RETIRE-WHEN: bot-commander-verified]

/// An artillery salvo of the team was fired, or failed when `fired` is false.
void noteArtilleryFire(int team, bool fired);
/// A squad received an order, from its leader or from the commander seat.
void noteSquadOrder(int team, int squadId, bool commanderOrder);
/// A player was killed; counted when the attacker is the seated bot.
void noteKill(world::IPlayer* attacker, world::IPlayer* victim, world::IObject* weapon);
/// Writes the round summary of every team that was active and starts the next round's counters.
/// Also restarts the settle time of the commander wish draw, which is policy, not log.
void roundEnd(const char* why);

#else

inline bool isEnabled(int) { return false; }
inline bool hidesSeatChangeFromAi(int, world::IPlayer*, const char*) { return false; }
inline bool allowsAiCommanderPost(int, int, const char*) { return false; }
inline bool takeOverFromBot(int, int) { return false; }
inline bool takeOverByMutiny(int, int) { return false; }
inline bool refusesSquadJoin(int, world::IPlayer*) { return false; }
inline void radioSquadOrder(int, int, const SquadOrder&) {}
inline bool radioRequestReply(int, int, const char*) { return false; }
inline void update() {}
inline void noteArtilleryFire(int, bool) {}
inline void noteSquadOrder(int, int, bool) {}
inline void noteKill(world::IPlayer*, world::IPlayer*, world::IObject*) {}
inline void roundEnd(const char*) {}

#endif

} // namespace botcommander
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_AIBOTCOMMANDER_H
