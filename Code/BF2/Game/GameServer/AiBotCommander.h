// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.botCommander policy. In gpm_coop a bot
// holds a team's commander seat, so the server accepts the commander tools that the strategic AI
// posts, while the strategic AI keeps commanding. A human who applies (or starts a mutiny against
// the bot) takes the seat at once. The bot is drawn at random; bots that want
// the seat get a bonus (AI/AIInterface/OpenBF2BotCommanderWish.h). No retail image has any of this.
// With the switch off (default), and in the client images, every function here answers "do what retail does".
// See META notes ai-console-switches.md.

#ifndef GAME_GAMESERVER_AIBOTCOMMANDER_H
#define GAME_GAMESERVER_AIBOTCOMMANDER_H

namespace dice {
namespace hfe {

namespace world { class IPlayer; }
struct SquadOrder;

namespace botcommander {

#if DEDICATED

/// True while the switch is on for the one-based team and the game mode is gpm_coop.
bool isEnabled(int team);

/// True when a commander seat change must not reach the strategic AI: the switch is on and the
/// player who takes or leaves the seat is a bot. The strategic AI then keeps commanding.
/// @param player The player taking or leaving the seat; may be null (answers false).
bool hidesSeatChangeFromAi(int team, world::IPlayer* player);

/// True when a commander tool event posted by the server itself (connection id -1) must pass the
/// sender check: the switch is on and the team's commander seat is empty or held by a bot. Events
/// from network connections are never affected.
bool allowsAiCommanderPost(int team, int connectionId);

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

/// Called when a round ends or is reset: restarts the settle time of the commander draw.
void roundEnd();

#else

inline bool isEnabled(int) { return false; }
inline bool hidesSeatChangeFromAi(int, world::IPlayer*) { return false; }
inline bool allowsAiCommanderPost(int, int) { return false; }
inline bool takeOverFromBot(int, int) { return false; }
inline bool takeOverByMutiny(int, int) { return false; }
inline bool refusesSquadJoin(int, world::IPlayer*) { return false; }
inline void radioSquadOrder(int, int, const SquadOrder&) {}
inline bool radioRequestReply(int, int, const char*) { return false; }
inline void update() {}
inline void roundEnd() {}

#endif

} // namespace botcommander
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_AIBOTCOMMANDER_H
