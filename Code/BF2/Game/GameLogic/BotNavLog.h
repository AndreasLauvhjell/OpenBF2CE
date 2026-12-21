// [TEMP] [CHOSEN, not recovered] Engine hook of openbf2.sv.ai.bot.navLog (dedicated server only).
// Read only. Implementation: Game/Main/OpenBF2BotNavLogConsole.cpp.
// [RETIRE-WHEN: bot-nav-cause-found] test tree only.

#ifndef GAME_GAMELOGIC_BOTNAVLOG_H
#define GAME_GAMELOGIC_BOTNAVLOG_H

namespace dice {
namespace hfe {
namespace botnavlog {

/// A live round began; round time in the log counts from here.
void roundStarted();

} // namespace botnavlog
} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_BOTNAVLOG_H
