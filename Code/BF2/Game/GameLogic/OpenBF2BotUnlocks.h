// [CHOSEN, not recovered] Personal mod: bots spawn with weapon unlocks.

#ifndef GAME_GAMELOGIC_OPENBF2BOTUNLOCKS_H
#define GAME_GAMELOGIC_OPENBF2BOTUNLOCKS_H

namespace dice {
namespace hfe {

class IGameLogic;
namespace world { class IObject; class IPlayer; }

/// Picks the weapon unlock tier of a bot for the life that is about to start and stores it as the
/// bot's chosen unlock level for its current kit and team. Does not check unlock ownership. The
/// player must have a valid team and kit. Returns the level, or -1 when the kit has no template.
int openBf2ChooseBotUnlock(world::IPlayer& bot, IGameLogic& logic);

/// Holds an unlock level for the next kit the server creates. A client learns a bot's chosen level
/// only with a later player state update, so the kit's create event has to carry it. A level of -1
/// holds nothing. The destructor drops a level that no kit took.
class OpenBf2PendingKitUnlock
{
public:
    explicit OpenBf2PendingKitUnlock(int level);
    ~OpenBf2PendingKitUnlock();

private:
    OpenBf2PendingKitUnlock(const OpenBf2PendingKitUnlock&);
    OpenBf2PendingKitUnlock& operator=(const OpenBf2PendingKitUnlock&);
};

/// Gives a just created kit the held level, once. The object must be a kit.
void openBf2ApplyPendingKitUnlock(world::IObject& kit);

} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_OPENBF2BOTUNLOCKS_H
