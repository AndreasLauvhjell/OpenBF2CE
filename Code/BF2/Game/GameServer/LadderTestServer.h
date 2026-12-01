// [CHOSEN, not recovered] Personal mod: the server side of the bot ladder test. It publishes the
// level's ladders and the human players' positions to the AI module through the settings repository
// (Core/OpenBF2LadderSettings.h). Dedicated-server image only.

#ifndef GAME_GAMESERVER_LADDERTESTSERVER_H
#define GAME_GAMESERVER_LADDERTESTSERVER_H

namespace dice {
namespace hfe {
namespace world {

// Call once per frame of a running round, before the AI update, so the AI always reads the current
// level's ladders. Does nothing while openbf2.sv.ai.bot.ladderTest is 0.
void ladderTestServerUpdate(float deltaTime);

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_LADDERTESTSERVER_H
