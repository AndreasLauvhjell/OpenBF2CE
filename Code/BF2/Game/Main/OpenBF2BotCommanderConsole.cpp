// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.botCommander console switches. No retail
// image defines them. Dedicated server image only.
//
//   openbf2.sv.ai.botCommander      0 / 1, default 0 (vanilla)
//   openbf2.sv.ai.botCommander.t1   team 1, -1 (default) = use the global value
//   openbf2.sv.ai.botCommander.t2   team 2, -1 (default) = use the global value
//
// The commander draw. All bots that may take the seat are in one weighted draw; bots that want it
// (AI/AIInterface/OpenBF2BotCommanderWish.h) get a bonus. Weight of a bot:
//   max(1, wishBaseWeight + wishRankWeight * rank) + wishBonus when it wants the seat
//
//   openbf2.sv.ai.botCommander.noWish[.t1/.t2]          no wishing bot on the team:
//                                                       0 (default) pick any bot, 1 no bot
//   openbf2.sv.ai.botCommander.wishBaseWeight[.t1/.t2]  draw weight of every bot, default 20
//   openbf2.sv.ai.botCommander.wishRankWeight[.t1/.t2]  extra weight per rank step, default 1
//   openbf2.sv.ai.botCommander.wishBonus[.t1/.t2]       added for a bot that wants the seat, default 50;
//                                                       1000000 or more: wishing bots always go first
//   openbf2.sv.ai.botCommander.wishSettleSeconds        wait after round start, default 5
//   openbf2.sv.ai.botCommander.wishReplaces             default 1: a wishing bot that appears after
//                                                       the draw may take the seat from a bot that
//                                                       does not wish
//
// The pick when no bot wishes the seat (bots that lead no squad, else squad leaders):
//
//   openbf2.sv.ai.botCommander.randomPick[.t1/.t2]      1 (default) weighted draw as above,
//                                                       0 the first in player order
//
// On .t1 / .t2, -1 (default) = use the global value.
//
// The values live in one OpenBf2AiBotCommanderState block, published in the class manager the first
// time any of these switches is set. The policy itself is in Game/GameServer/AiBotCommander.cpp.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiBotCommanderState.h"
#include "../../Core/ClassManager.h"
#include "../GameServer/AiBotCommanderWishSettings.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

OpenBf2AiBotCommanderState& commanderState()
{
    static OpenBf2AiBotCommanderState state = { { 0, -1, -1 }, { -1, -1 }, { false, false } };
    return state;
}

bool g_published = false;

int botCommanderGet(int scope)
{
    return commanderState().enabled[scope];
}

/// Console setter for one switch scope (0 = global, 1 / 2 = .t1 / .t2).
struct BotCommanderSetter
{
    explicit BotCommanderSetter(int scope) : m_scope(scope) {}
    void operator()(int value) const
    {
        commanderState().enabled[m_scope] = value;
        if (!g_published && classManager)
        {
            classManager->registerSimpleSingleton(std::string(kOpenBf2AiBotCommanderStateName),
                                                  &commanderState());
            g_published = true;
        }
    }
    int m_scope;
};

OpenBf2BotCommanderWishSettings& wish()
{
    return openBf2BotCommanderWishSettings();
}

int wishGet(const int& value)
{
    return value;
}

/// Console setter of one number of the commander wish draw.
struct WishSetter
{
    explicit WishSetter(int& value) : m_value(&value) {}
    void operator()(int value) const { *m_value = value; }
    int* m_value;
};

} // anonymous namespace

OpenBf2BotCommanderWishSettings& openBf2BotCommanderWishSettings()
{
    static OpenBf2BotCommanderWishSettings settings = { { 0, -1, -1 }, { 20, -1, -1 },
                                                        { 1, -1, -1 }, 5, 1,
                                                        { 1, -1, -1 }, { 50, -1, -1 } };
    return settings;
}

/// The published block, or null while no botCommander switch has been set.
OpenBf2AiBotCommanderState* openBf2AiBotCommanderState()
{
    return g_published ? &commanderState() : 0;
}

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 1 = in gpm_coop a bot holds the commander seat of the team until a human applies (vanilla 0).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander", int, true, botCommanderGet(0),
                              BotCommanderSetter(0), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.t1", int, true, botCommanderGet(1),
                              BotCommanderSetter(1), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.t2", int, true, botCommanderGet(2),
                              BotCommanderSetter(2), "openbf2.console")

// The commander wish draw; see the file header.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.noWish", int, true,
                              wishGet(wish().noWish[0]),
                              WishSetter(wish().noWish[0]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.noWish.t1", int, true,
                              wishGet(wish().noWish[1]),
                              WishSetter(wish().noWish[1]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.noWish.t2", int, true,
                              wishGet(wish().noWish[2]),
                              WishSetter(wish().noWish[2]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishBaseWeight", int, true,
                              wishGet(wish().baseWeight[0]),
                              WishSetter(wish().baseWeight[0]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishBaseWeight.t1", int, true,
                              wishGet(wish().baseWeight[1]),
                              WishSetter(wish().baseWeight[1]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishBaseWeight.t2", int, true,
                              wishGet(wish().baseWeight[2]),
                              WishSetter(wish().baseWeight[2]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishRankWeight", int, true,
                              wishGet(wish().rankWeight[0]),
                              WishSetter(wish().rankWeight[0]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishRankWeight.t1", int, true,
                              wishGet(wish().rankWeight[1]),
                              WishSetter(wish().rankWeight[1]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishRankWeight.t2", int, true,
                              wishGet(wish().rankWeight[2]),
                              WishSetter(wish().rankWeight[2]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishSettleSeconds", int, true,
                              wishGet(wish().settleSeconds),
                              WishSetter(wish().settleSeconds), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishReplaces", int, true,
                              wishGet(wish().replaces),
                              WishSetter(wish().replaces), "openbf2.console")

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishBonus", int, true,
                              wishGet(wish().wishBonus[0]),
                              WishSetter(wish().wishBonus[0]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishBonus.t1", int, true,
                              wishGet(wish().wishBonus[1]),
                              WishSetter(wish().wishBonus[1]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.wishBonus.t2", int, true,
                              wishGet(wish().wishBonus[2]),
                              WishSetter(wish().wishBonus[2]), "openbf2.console")

// The pick without a wish; see the file header.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.randomPick", int, true,
                              wishGet(wish().randomPick[0]),
                              WishSetter(wish().randomPick[0]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.randomPick.t1", int, true,
                              wishGet(wish().randomPick[1]),
                              WishSetter(wish().randomPick[1]), "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.botCommander.randomPick.t2", int, true,
                              wishGet(wish().randomPick[2]),
                              WishSetter(wish().randomPick[2]), "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
