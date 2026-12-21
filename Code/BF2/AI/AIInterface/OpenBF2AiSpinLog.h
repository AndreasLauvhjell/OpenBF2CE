// [TEMP] [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.spinLog, why a bot turns on the spot.
// The dedicated server publishes one block in the class manager the first time a spinLog switch is
// set (console side and writer: Game/Main/OpenBF2BotSpinLogConsole.cpp); the AIDLL
// (AI/AIDLL/AI/AIBot/BotSpinLog.cpp) finds it there. Without the block nothing is queried.
// [RETIRE-WHEN: bot-spin-cause-found] test tree only.

#ifndef AI_AIINTERFACE_OPENBF2AISPINLOG_H
#define AI_AIINTERFACE_OPENBF2AISPINLOG_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the bot spin log block.
static const char* const kOpenBF2AiSpinLogName = "OpenBF2AiSpinLog";

struct OpenBF2AiSpinLog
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

#endif // AI_AIINTERFACE_OPENBF2AISPINLOG_H
