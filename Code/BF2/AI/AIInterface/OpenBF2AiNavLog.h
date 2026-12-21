// [TEMP] [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.navLog, why a bot on the ground goes nowhere.
// The dedicated server publishes one block in the class manager the first time a navLog switch is
// set (console side and writer: Game/Main/OpenBF2BotNavLogConsole.cpp); the AIDLL
// (AI/AIDLL/AI/AIBot/BotNavLog.cpp) finds it there. Without the block nothing is queried.
// [RETIRE-WHEN: bot-nav-cause-found] test tree only.

#ifndef AI_AIINTERFACE_OPENBF2AINAVLOG_H
#define AI_AIINTERFACE_OPENBF2AINAVLOG_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the bot navigation log block.
static const char* const kOpenBF2AiNavLogName = "OpenBF2AiNavLog";

struct OpenBF2AiNavLog
{
    /// Switch per scope: 0 global, 1 and 2 the .t1 / .t2 overrides (negative: use global).
    float values[3];

    /// Engine service: writes "[EV <tag>] run= rnd= t= p= name= team= map= <rest>".
    void (*line)(const char* tag, int playerId, int team, const char* rest);

    bool on(int side) const
    {
        if ((side == 1 || side == 2) && !(values[side] < 0.0f))
            return values[side] != 0.0f;
        return values[0] > 0.0f;
    }
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AINAVLOG_H
