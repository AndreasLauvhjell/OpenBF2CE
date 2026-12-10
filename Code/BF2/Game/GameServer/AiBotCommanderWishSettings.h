// [CHOSEN, not recovered] Personal mod: the numbers of the commander draw of
// openbf2.sv.ai.botCommander. Written by Game/Main/OpenBF2BotCommanderConsole.cpp, read by
// Game/GameServer/AiBotCommander.cpp. Dedicated server image only.

#ifndef GAME_GAMESERVER_AIBOTCOMMANDERWISHSETTINGS_H
#define GAME_GAMESERVER_AIBOTCOMMANDERWISHSETTINGS_H

namespace dice {
namespace hfe {

struct OpenBf2BotCommanderWishSettings
{
    enum { kScopeCount = 3 };       // [0] global, [1] / [2] team 1 / 2 (negative = use global)
    // A wishBonus of this size or more: wishing bots always go first.
    enum { kExclusiveWishBonus = 1000000 };

    int noWish[kScopeCount];        // no wishing bot on the team: 0 pick any bot, 1 no bot
    int baseWeight[kScopeCount];    // draw weight of every bot
    int rankWeight[kScopeCount];    // added to the weight per rank step
    int settleSeconds;              // wait after round start before the first pick
    int replaces;                   // 1: a wishing bot replaces a seated bot that does not wish
    int randomPick[kScopeCount];    // pick without a wish: 1 random bot, 0 first in player order
    int wishBonus[kScopeCount];     // added to the weight of a wishing bot

    /// The team's value of one per-team setting; never negative.
    static int forTeam(const int (&values)[kScopeCount], int team)
    {
        const int own = (team >= 1 && team < kScopeCount) ? values[team] : -1;
        const int value = own < 0 ? values[0] : own;
        return value < 0 ? 0 : value;
    }
};

/// The current values; the defaults while no switch has been set.
OpenBf2BotCommanderWishSettings& openBf2BotCommanderWishSettings();

} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_AIBOTCOMMANDERWISHSETTINGS_H
