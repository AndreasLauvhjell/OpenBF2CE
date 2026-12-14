// [CHOSEN, not recovered] openbf2.sv.ai.bot.reenterDelay (docs/retail-fixes.md, "A bot does not climb
// straight back into the seat it left"). The dedicated server publishes one block in the class manager
// the first time the switch is set (Game/Main/OpenBF2BotReenterConsole.cpp); the AI library reads it
// (AI/AIDLL/AI/AIBotBehaviour/BotReenterDelay.h). Without the block the default applies.

#ifndef AI_AIINTERFACE_OPENBF2AIREENTERDELAY_H
#define AI_AIINTERFACE_OPENBF2AIREENTERDELAY_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the block.
static const char* const kOpenBF2AiReenterDelayName = "OpenBF2AiReenterDelay";

/// Seconds used until the console sets another value.
static const float kOpenBF2AiReenterDelayDefault = 15.0f;

struct OpenBF2AiReenterDelay
{
    /// 0 or less: retail, the bot may pick the object it just left.
    float seconds;
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AIREENTERDELAY_H
