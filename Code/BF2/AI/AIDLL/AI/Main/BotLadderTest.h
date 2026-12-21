// [CHOSEN, not recovered] Personal mod: the bot ladder test (openbf2.sv.ai.bot.ladderTest 1).
// While it is on, bots of the chosen kit leave their orders and combat, walk to a ladder, climb it,
// stay on top, climb down and take the next one. Off (the default) leaves every bot as before.

#ifndef AI_AIDLL_AI_MAIN_BOTLADDERTEST_H
#define AI_AIDLL_AI_MAIN_BOTLADDERTEST_H

namespace dice {
namespace hfe {
namespace ai {

class Bot;

namespace laddertest {

// BotManager::actionExecutePlan calls this for every living bot it is about to run. True means the
// test wrote the bot's inputs for this tick and the bot's own plan must not run.
bool drive(Bot* bot);

// True while the test controls the bot; BotMain::decisionMaking then makes no plan.
bool isDriving(unsigned int botId);

// The bot is dead, deactivated or without a squad member: the test lets go of it.
void noteInactive(Bot* bot);

// Retail's stuck rule is about to respawn the bot; only logged.
void noteStuckRespawn(Bot* bot);

} // namespace laddertest
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_BOTLADDERTEST_H
