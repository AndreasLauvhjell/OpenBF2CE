// [TEMP] [CHOSEN, not recovered] Engine hook of openbf2.sv.ai.bot.spinLog (dedicated server only).
// Read only. Implementation: Game/Main/OpenBF2BotSpinLogConsole.cpp.
// [RETIRE-WHEN: bot-spin-cause-found] test tree only.

#ifndef GAME_GAMELOGIC_BOTSPINLOG_H
#define GAME_GAMELOGIC_BOTSPINLOG_H

namespace dice {
namespace hfe {
namespace botspinlog {

/// A live round began; round time in the log counts from here.
void roundStarted();

} // namespace botspinlog
} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_BOTSPINLOG_H
