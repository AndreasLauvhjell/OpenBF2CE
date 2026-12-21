// [TEMP] [CHOSEN, not recovered] Engine hook of openbf2.sv.ai.bot.lookLog (dedicated server only).
// Read only. Implementation: Game/Main/OpenBF2BotLookLogConsole.cpp.
// [RETIRE-WHEN: bot-look-cause-found] test tree only.

#ifndef GAME_GAMELOGIC_BOTLOOKLOG_H
#define GAME_GAMELOGIC_BOTLOOKLOG_H

namespace dice {
namespace hfe {
namespace botlooklog {

/// A live round began; round time in the log counts from here.
void roundStarted();

} // namespace botlooklog
} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_BOTLOOKLOG_H
