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
// so retail clients need nothing. The sender's own client still plays its shout locally.
//   openbf2.sv.ai.bot.reloadShoutMinInterval <s>  bots only: at least this many whole seconds between two
//                                                reload shouts of one bot, default 10 (0 = no limit beyond
//                                                the reload callout interval of RadioGLComp::playReloadMessage).
//                                                One value for both teams: a voice interval, not a tactic.
// [RETIRE-WHEN: never; a server setting]
#ifndef GAME_GAMESERVER_COVERTRELOADPOLICY_H
#define GAME_GAMESERVER_COVERTRELOADPOLICY_H

namespace dice {
namespace hfe {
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
inline void setCovertReloadShout(bool on) { mutablePolicy().enabled = on; }
inline void setCovertReloadRadius(int metres)
{
    mutablePolicy().friendlyRadius = metres < 0 ? 0 : (metres > 1000 ? 1000 : metres);
}
inline void setCovertReloadMinFriendlies(int count)
{
    mutablePolicy().minFriendlies = count < 0 ? 0 : (count > 64 ? 64 : count);
}
inline void setBotReloadShoutMinInterval(int seconds)
{
    mutablePolicy().botMinInterval = seconds < 0 ? 0 : (seconds > 600 ? 600 : seconds);
}

} // namespace covert_reload
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_COVERTRELOADPOLICY_H
