// [CHOSEN, not recovered] Server policy for the reload shout (AUTO_MOODGP_reloading). Console, on the
// "openbf2" object (bound in Game/Main/OpenBF2Console.cpp), normally set in
// mods/<mod>/settings/openbf2-serversettings.con:
//   openbf2.sv.covertreloadshout <0|1>           1 = the server drops a reload shout unless enough
//                                                friendlies stand close to the sender; 0 (default) =
//                                                every reload shout is relayed as before.
//   openbf2.sv.covertreloadshoutfriendlyradius <m>  whole metres, default 15 (0..1000).
//   openbf2.sv.covertreloadshoutminfriendlies <n>   at least this many living team mates within the
//                                                radius, default 1 (0..64; 0 = never drops).
// The check runs where the server takes in a radio message (GameServer::handleRadioMessageReceivedEvent),
// so retail clients need nothing. An OpenBF2 client gets the three values (MSG_COVERT_RELOAD_SETTINGS)
// and does not play its own shout locally when the server would drop it; a retail client still does.
//   openbf2.sv.ai.bot.reloadShoutMinInterval <s>  bots only: at least this many whole seconds between two
//                                                reload shouts of one bot, default 10 (0 = no limit beyond
//                                                the 3 s of RadioGLComp::playReloadMessage). One value for
//                                                both teams: a voice interval, not a tactic.
// [RETIRE-WHEN: never; a server setting]
#ifndef GAME_GAMESERVER_COVERTRELOADPOLICY_H
#define GAME_GAMESERVER_COVERTRELOADPOLICY_H

#include "../Objects/IPlayer.h"
#include "../Objects/IObject.h"
#include "../../Scene/Object/PlayerManager.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <list>
#if defined(__has_include)
#if __has_include("../../Core/TempLog.h")
#include "../../Core/TempLog.h"
#define COVERT_RELOAD_HAS_TEMPLOG 1
#endif
#endif

namespace dice {
namespace hfe {
namespace openbf2_channel {
void serverCovertReloadSettingsChanged();   // Game/Common/OpenBF2Channel.cpp
}
namespace covert_reload {

struct CovertReloadPolicy
{
    bool enabled;          // sv.covertreloadshout (default 0)
    int  friendlyRadius;   // sv.covertreloadshoutfriendlyradius, metres (default 15)
    int  minFriendlies;    // sv.covertreloadshoutminfriendlies (default 1)
    int  botMinInterval;   // sv.ai.bot.reloadShoutMinInterval, seconds (default 10)
};

inline CovertReloadPolicy& mutablePolicy()
{
    static CovertReloadPolicy value = {false, 15, 1, 10};
    return value;
}

inline const CovertReloadPolicy& covertReloadPolicy() { return mutablePolicy(); }
inline void setCovertReloadShout(bool on)
{
    mutablePolicy().enabled = on;
    openbf2_channel::serverCovertReloadSettingsChanged();
}
inline void setCovertReloadRadius(int metres)
{
    mutablePolicy().friendlyRadius = metres < 0 ? 0 : (metres > 1000 ? 1000 : metres);
    openbf2_channel::serverCovertReloadSettingsChanged();
}
inline void setCovertReloadMinFriendlies(int count)
{
    mutablePolicy().minFriendlies = count < 0 ? 0 : (count > 64 ? 64 : count);
    openbf2_channel::serverCovertReloadSettingsChanged();
}
inline void setBotReloadShoutMinInterval(int seconds)
{
    mutablePolicy().botMinInterval = seconds < 0 ? 0 : (seconds > 600 ? 600 : seconds);
}

// The client's copy of the server's values (MSG_COVERT_RELOAD_SETTINGS). Without an OpenBF2 server the
// client never silences its own shout.
struct ClientCovertReload
{
    bool fromServer;
    bool enabled;
    int  friendlyRadius;
    int  minFriendlies;
};

inline ClientCovertReload& clientPolicy()
{
    static ClientCovertReload value = {false, false, 15, 1};
    return value;
}
inline void receiveServerPolicy(bool on, int metres, int count)
{
    ClientCovertReload& c = clientPolicy();
    c.fromServer = true;
    c.enabled = on;
    c.friendlyRadius = metres < 0 ? 0 : (metres > 1000 ? 1000 : metres);
    c.minFriendlies = count < 0 ? 0 : (count > 64 ? 64 : count);
}
inline void forgetServerPolicy()
{
    ClientCovertReload& c = clientPolicy();
    c.fromServer = false;
    c.enabled = false;
}

inline bool isReloadShout(const char* message)
{
    return message && std::strcmp(message, "AUTO_MOODGP_reloading") == 0;
}

// Living team mates of sender (bots included) within radius of its body, counted up to stopAt.
inline int friendliesNear(world::IPlayer* sender, int radius, int stopAt)
{
    if (!sender || !world::playerManager)
        return 0;
    world::IObject* const senderBody = sender->getVehicle();
    if (!senderBody)
        return 0;
    const Vec3 origin = senderBody->getAbsolutePosition();
    const float limit = static_cast<float>(radius);
    const float limitSq = limit * limit;
    int friendlies = 0;
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        world::IPlayer* const other = *it;
        if (!other || other == sender || !other->getIsAlive() || other->getTeam() != sender->getTeam())
            continue;
        world::IObject* const body = other->getVehicle();
        if (!body)
            continue;
        const Vec3& position = body->getAbsolutePosition();
        const float dx = position.x - origin.x;
        const float dy = position.y - origin.y;
        const float dz = position.z - origin.z;
        if (dx * dx + dy * dy + dz * dz <= limitSq && ++friendlies >= stopAt)
            break;
    }
    return friendlies;
}

// True when a policy with these values drops sender's shout.
inline bool dropsShout(bool enabled, int radius, int minFriendlies, world::IPlayer* sender)
{
    if (!enabled || minFriendlies <= 0 || !sender || !sender->getVehicle())
        return false;
    return friendliesNear(sender, radius, minFriendlies) < minFriendlies;
}

// [TEMP] [CHOSEN, not recovered] BF2_LOG_COVERTRELOAD on the client and for the bot interval; the
// server's relay/DROP lines come from GameServer.cpp. [RETIRE-WHEN: covert-reload-verified]
inline void tempLog(const char* format, ...)
{
    static const char* const named = std::getenv("BF2_LOG_COVERTRELOAD");
    if (!named || !*named || std::strcmp(named, "0") == 0)
        return;
#if defined(COVERT_RELOAD_HAS_TEMPLOG)
    if (!templog::enabled())
        return;
#endif
    static std::FILE* file = 0;
    if (!file)
    {
        file = std::fopen(named, "a");
        if (!file)
            return;
    }
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fflush(file);
}

} // namespace covert_reload
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_COVERTRELOADPOLICY_H
