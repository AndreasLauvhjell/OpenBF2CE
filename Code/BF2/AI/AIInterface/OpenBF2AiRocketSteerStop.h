// [CHOSEN, not recovered] openbf2.sv.ai.bot.rocketSteerStop (docs/retail-fixes.md, "A bot stops
// steering a wire-guided rocket that has passed its target"). The dedicated server publishes one block
// in the class manager the first time the switch is set (Game/Main/OpenBF2BotRocketSteerConsole.cpp);
// the AI library reads it (AI/AIDLL/AI/AIBotActionPlan/BotRocketSteerStop.h). Without the block the
// default applies.

#ifndef AI_AIINTERFACE_OPENBF2AIROCKETSTEERSTOP_H
#define AI_AIINTERFACE_OPENBF2AIROCKETSTEERSTOP_H

namespace dice {
namespace hfe {

/// Class manager simple-singleton name of the block.
static const char* const kOpenBF2AiRocketSteerStopName = "OpenBF2AiRocketSteerStop";

struct OpenBF2AiRocketSteerStop
{
    /// 0: retail, the bot keeps steering until the rocket is gone. Anything else: it stops once passed.
    float on;
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AIROCKETSTEERSTOP_H
