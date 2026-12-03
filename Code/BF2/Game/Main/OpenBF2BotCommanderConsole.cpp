// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.botCommander console switches. No retail
// image defines them. Dedicated server image only.
//
//   openbf2.sv.ai.botCommander      0 / 1, default 0 (vanilla)
//   openbf2.sv.ai.botCommander.t1   team 1, -1 (default) = use the global value
//   openbf2.sv.ai.botCommander.t2   team 2, -1 (default) = use the global value
//
// The values live in one OpenBf2AiBotCommanderState block, published in the class manager the first
// time any of these switches is set. The policy itself is in Game/GameServer/AiBotCommander.cpp.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiBotCommanderState.h"
#include "../../Core/ClassManager.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

OpenBf2AiBotCommanderState& commanderState()
{
    static OpenBf2AiBotCommanderState state = { { 0, -1, -1 }, { -1, -1 }, true,
                                                { false, false }, 0, 0u, 0.0, { 0u, 0u }, { 0u, 0u } };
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

} // anonymous namespace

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

} // namespace hfe
} // namespace dice

#endif // DEDICATED
