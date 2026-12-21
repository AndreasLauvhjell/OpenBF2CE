// [CHOSEN, not recovered] Personal mod: the server side of the bot ladder test. It publishes the
// level's ladders and the human players' positions to the AI module through the settings repository
// (Core/OpenBF2LadderSettings.h). Dedicated-server image only.

#ifndef GAME_GAMESERVER_LADDERTESTSERVER_H
#define GAME_GAMESERVER_LADDERTESTSERVER_H

namespace dice {
namespace hfe {
namespace world {

class ISoldier;

// [TEMP] openbf2.ladder.log: a soldier touched a ladder. `reason` says why Ladder::handleCollision
// did or did not mount it. `facing` is the dot product of the ladder's and the soldier's forward
// axes, `pitch` the view pitch in degrees (positive looks down), `fromFront` the side test.
// At most one line per ladder and player every half second, or when the reason changes.
void ladderTestLogMount(int ladderId, ISoldier* soldier, const char* reason, float facing, float pitch,
                        bool fromFront, float belowTop);

// Call once per frame of a running round, before the AI update, so the AI always reads the current
// level's ladders. Does nothing while openbf2.sv.ai.bot.ladderTest is 0.
void ladderTestServerUpdate(float deltaTime);

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_LADDERTESTSERVER_H
