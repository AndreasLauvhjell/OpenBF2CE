// [CHOSEN, not recovered] Personal mod: how often a bot spawns with a weapon unlock. No retail image
// has these values. Written by the console (openbf2.sv.ai.bot.unlock*,
// Game/Main/OpenBF2BotUnlockConsole.cpp), read by Game/GameLogic/OpenBF2BotUnlocks.cpp.

#ifndef CORE_OPENBF2BOTUNLOCKSETTINGS_H
#define CORE_OPENBF2BOTUNLOCKSETTINGS_H

namespace dice {
namespace hfe {

struct OpenBf2BotUnlockSettings
{
    int enabled;          // 0 = bots always carry the default weapon (vanilla, the default)
    int unlock1Percent;   // chance of unlock tier 1 per spawn
    int unlock2Percent;   // chance of unlock tier 2 per spawn
};

inline OpenBf2BotUnlockSettings& openBf2BotUnlockSettings()
{
    static OpenBf2BotUnlockSettings settings = { 0, 25, 25 };
    return settings;
}

} // namespace hfe
} // namespace dice

#endif // CORE_OPENBF2BOTUNLOCKSETTINGS_H
