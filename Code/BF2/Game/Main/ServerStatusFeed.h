// [CHOSEN, not recovered] Kill feed and chat history for the expanded dedicated-server status screen
// (Game/Main/StatusMonitor.cpp). This is an OpenBF2 mod feature: no retail image keeps either list.
// GameLogicDamage::serverGiveDamage reports each kill it announces to the clients, and
// GameServer::handleStringReceivedEvent reports each chat message; StatusMonitor::update reads the
// newest lines back. Every producer and the reader run on the server's main frame thread, so the
// lists carry no lock. Both lists are capped and survive map changes. Only the dedicated image feeds
// them; the client image links this file because StatusMonitor.cpp is shared, and its lists stay empty.
#ifndef GAME_MAIN_SERVERSTATUSFEED_H
#define GAME_MAIN_SERVERSTATUSFEED_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace status_feed {

// Records one kill. killerTeam / victimTeam are the game's team numbers (1 or 2); an empty killer
// name records a death without a killer (a crash, a fall or a suicide). weapon is the template name
// of the weapon or vehicle credited with the kill, and may be empty. metres is the shot distance
// (projectile start to victim) or negative when the kill had no projectile; headshot is a killing
// hit on the Human_head material.
void addKill(const std::string& killer, int killerTeam, const std::string& victim, int victimTeam,
             const std::string& weapon, bool teamKill, float metres, bool headshot);

// The round's longest kill and longest headshot (teamkills and suicides do not count).
struct LongestKill
{
    float       metres;     // negative while there is none
    std::string killer;
    int         killerTeam;
    std::string victim;
    std::string weapon;
};
const LongestKill& longestKill();
const LongestKill& longestHeadshot();

// Clears the round records above; the kill feed and chat lines are kept. StatusMonitor calls it when
// a round starts.
void resetRound();

// Records one chat line. senderTeam is 0 for the server itself; channel is the channel name
// GameServer passes to Python ("Global", "Team", "Squad", ...).
void addChat(const std::string& sender, int senderTeam, const std::string& channel,
             const std::string& text);

// Copies at most maxLines of the newest formatted lines into out, oldest first.
void getKillLines(std::vector<std::string>& out, std::size_t maxLines);
void getChatLines(std::vector<std::string>& out, std::size_t maxLines);

} // namespace status_feed
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_SERVERSTATUSFEED_H
