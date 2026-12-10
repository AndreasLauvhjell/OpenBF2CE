// [CHOSEN, not recovered] Personal mod: bots spawn with weapon unlocks.

#ifndef GAME_GAMELOGIC_OPENBF2BOTUNLOCKS_H
#define GAME_GAMELOGIC_OPENBF2BOTUNLOCKS_H

namespace dice {
namespace hfe {

class IGameLogic;
namespace world { class IPlayer; }

/// Picks the weapon unlock tier of a bot for the life that is about to start and stores it as the
/// bot's chosen unlock level for its current kit and team. Call it before the kit is picked up; the
/// pickup reads the level. Does not check unlock ownership. The player must have a valid team and
/// kit.
void openBf2ChooseBotUnlock(world::IPlayer& bot, IGameLogic& logic);

} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_OPENBF2BOTUNLOCKS_H
