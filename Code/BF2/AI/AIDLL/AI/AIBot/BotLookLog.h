// [TEMP] [CHOSEN, not recovered] AIDLL side of openbf2.sv.ai.bot.lookLog: why a walking bot looks away
// from where it walks. Read only: no random draws, nothing is written in the bot or the sensing agent,
// and nothing is queried while the switch is off for the bot's team.
// [RETIRE-WHEN: bot-look-cause-found] test tree only.

#ifndef AI_AIDLL_AI_AIBOT_BOTLOOKLOG_H
#define AI_AIDLL_AI_AIBOT_BOTLOOKLOG_H

namespace dice {
namespace hfe {
namespace ai {

class BotMain;
class SensingAgent;

namespace looklog {

/// The sensing agent made a quadrant decision (SensingAgent::update), before it clears its inputs.
void decided(BotMain* bot, const SensingAgent* agent, int quadrant);

/// The sensing agent made a look-along-the-move plan instead (no fire allowed, prone or swimming).
void decidedDirection(BotMain* bot);

/// Called once per BotMain::planExecution, after the sensing agent ran.
void update(BotMain* bot);

} // namespace looklog
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOT_BOTLOOKLOG_H
