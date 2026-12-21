// [TEMP] [CHOSEN, not recovered] AIDLL side of openbf2.sv.ai.bot.navLog: why a bot on the ground goes nowhere
// (circles within a few metres, or stands still, with no path). Read only: no random draws, nothing is
// written in the bot, and nothing is queried while the switch is off for the bot's team.
// [RETIRE-WHEN: bot-nav-cause-found] test tree only.

#ifndef AI_AIDLL_AI_AIBOT_BOTNAVLOG_H
#define AI_AIDLL_AI_AIBOT_BOTNAVLOG_H

namespace dice {
namespace hfe {
namespace ai {

class BotMain;

namespace navlog {

/// A behaviour was asked for a plan: `behaviour` is its index, `gotPlan` whether it made one, `initiated`
/// whether its pattern was initiated (only read when no plan came back), `fromDecision` 1 for the decision
/// step, 0 for the default plan in planExecution.
void planGenerated(BotMain* bot, int behaviour, bool gotPlan, bool initiated, bool fromDecision);

/// One [EV <tag>] line about a bot, while navLog is on for its team; at most one per bot and tag in
/// `minInterval` seconds (0: every call).
void event(BotMain* bot, const char* tag, double minInterval);

/// Called once per BotMain::planExecution, after the plan ran (or was skipped).
void update(BotMain* bot);

} // namespace navlog
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOT_BOTNAVLOG_H
