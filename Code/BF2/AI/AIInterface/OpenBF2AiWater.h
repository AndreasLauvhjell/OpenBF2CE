// [CHOSEN, not recovered] Personal mod: settings of the bot water rescue (AI/AIDLL/AI/Main/WaterEscape.h)
// and the writer of its [TEMP] log. The dedicated server publishes one block in the class manager
// (console side: Game/Main/OpenBF2WaterEscapeConsole.cpp); the AIDLL finds it there and uses the
// defaults below until it does.

#ifndef AI_AIINTERFACE_OPENBF2AIWATER_H
#define AI_AIINTERFACE_OPENBF2AIWATER_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the water rescue block.
static const char* const kOpenBF2AiWaterName = "OpenBF2AiWater";

struct OpenBF2AiWater
{
    bool  escape;          // openbf2.sv.ai.waterEscape: 1 = rescue, 0 = do nothing (log only)
    float stuckSeconds;    // openbf2.sv.ai.waterEscapeStuckTime
    float searchMin;       // openbf2.sv.ai.waterEscapeSearchMin: minimum horizontal landing distance
    float searchMax;       // openbf2.sv.ai.waterEscapeSearchMax
    int   attempts;        // openbf2.sv.ai.waterEscapeAttempts: before the respawn
    bool  log;             // [TEMP] openbf2.sv.ai.bot.waterLog

    /// [TEMP] Engine service: writes "[EV water] run= rnd= t= p= name= team= map= <rest>".
    void (*line)(const char* tag, int playerId, int team, const char* rest);
};

inline OpenBF2AiWater openBf2AiWaterDefaults()
{
    OpenBF2AiWater block = { true, 8.0f, 5.0f, 40.0f, 3, false, 0 };
    return block;
}

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AIWATER_H
