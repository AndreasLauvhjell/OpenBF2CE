// [TEMP] [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.lookLog, why a bot turns on the spot.
// The dedicated server publishes one block in the class manager the first time a lookLog switch is
// set (console side and writer: Game/Main/OpenBF2BotLookLogConsole.cpp); the AIDLL
// (AI/AIDLL/AI/AIBot/BotLookLog.cpp) finds it there. Without the block nothing is queried.
// [RETIRE-WHEN: bot-look-cause-found] test tree only.

#ifndef AI_AIINTERFACE_OPENBF2AILOOKLOG_H
#define AI_AIINTERFACE_OPENBF2AILOOKLOG_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the bot look-weight log block.
static const char* const kOpenBF2AiLookLogName = "OpenBF2AiLookLog";

struct OpenBF2AiLookLog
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

#endif // AI_AIINTERFACE_OPENBF2AILOOKLOG_H
