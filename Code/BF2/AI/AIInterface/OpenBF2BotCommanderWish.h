// [CHOSEN, not recovered] Personal mod: the seam between the bot commander policy
// (openbf2.sv.ai.botCommander, Game/GameServer/AiBotCommander.cpp) and the bot profile system that
// knows which bots want to be commander. No retail image has it.
//
// The profile side implements the interface and publishes it in the class manager:
//
//   classManager->registerSimpleSingleton(std::string(kOpenBf2BotCommanderWishName),
//                                         static_cast<IOpenBf2BotCommanderWish*>(this));
//
// and removes it with unregisterSimpleSingleton before the object dies (registration does not
// replace an existing entry). While nothing is registered, no bot wants the seat.
// Contract: botWantsCommander is a pure wish; a server without the commander policy ignores it.

#ifndef AI_AIINTERFACE_OPENBF2BOTCOMMANDERWISH_H
#define AI_AIINTERFACE_OPENBF2BOTCOMMANDERWISH_H

namespace dice {
namespace hfe {

const char* const kOpenBf2BotCommanderWishName = "OpenBF2BotCommanderWish";

class IOpenBf2BotCommanderWish
{
public:
    /// True when the bot with this player id wants the commander seat. Asked on the game thread,
    /// only for bots that are on a team. The answer must not depend on whether the bot is alive.
    virtual bool botWantsCommander(int playerId) = 0;

protected:
    ~IOpenBf2BotCommanderWish() {}
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2BOTCOMMANDERWISH_H
