// [CHOSEN, not recovered] Engine hook of the bot water rescue (dedicated server only).
// Implementation: Game/Main/OpenBF2WaterEscapeConsole.cpp.

#ifndef GAME_GAMELOGIC_WATERESCAPEHOOK_H
#define GAME_GAMELOGIC_WATERESCAPEHOOK_H

namespace dice {
namespace hfe {
namespace waterescapehook {

/// A live round began: publishes the settings block and restarts the log's round time.
void roundStarted();

} // namespace waterescapehook
} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_WATERESCAPEHOOK_H
