// [CHOSEN, not recovered] Personal mod: bot weapon unlock switches. No retail image defines them.
// Dedicated server image only.
//
//   openbf2.sv.ai.bot.unlocks          0 / 1, default 0. 0 = default weapons only (vanilla)
//   openbf2.sv.ai.bot.unlock1Percent   chance of unlock tier 1 per spawn, default 25
//   openbf2.sv.ai.bot.unlock2Percent   chance of unlock tier 2 per spawn, default 25
//
// The rest is the default weapon. The policy is in Game/GameLogic/OpenBF2BotUnlocks.cpp.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../Core/OpenBF2BotUnlockSettings.h"

namespace dice {
namespace hfe {

namespace {

/// Console setter of one value, clamped to [0, maximum].
struct BotUnlockSetter
{
    BotUnlockSetter(int& value, int maximum) : m_value(&value), m_maximum(maximum) {}
    void operator()(int value) const
    {
        *m_value = value < 0 ? 0 : (value > m_maximum ? m_maximum : value);
    }
    int* m_value;
    int m_maximum;
};

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.unlocks", int, true, openBf2BotUnlockSettings().enabled,
                              BotUnlockSetter(openBf2BotUnlockSettings().enabled, 1),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.unlock1Percent", int, true,
                              openBf2BotUnlockSettings().unlock1Percent,
                              BotUnlockSetter(openBf2BotUnlockSettings().unlock1Percent, 100),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.unlock2Percent", int, true,
                              openBf2BotUnlockSettings().unlock2Percent,
                              BotUnlockSetter(openBf2BotUnlockSettings().unlock2Percent, 100),
                              "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
