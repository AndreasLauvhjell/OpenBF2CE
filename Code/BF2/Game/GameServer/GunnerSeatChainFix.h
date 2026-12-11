// [CHOSEN, not recovered] openbf2.sv.gunner.seatchainfix 0/1: the live switch for the retail fix
// "A soldier in a seat without its own collision part can be hit" (docs/retail-fixes.md,
// markSeatChainDirty in Game/Objects/Game/PlayerControlObject.cpp).
//
//   1 (default) a seat whose seat object has no collision part marks the vehicle's test chain dirty
//     after attaching its soldier, so bullets test him
//   0 retail: that soldier stays off the chain until something else marks it dirty
//
// Read each time a soldier is seated; a soldier already in a seat keeps the state from when he sat
// down. Console: Game/Main/OpenBF2Console.cpp (dedicated image); operator file:
// mods/<mod>/settings/openbf2-serversettings.con. The client keeps the default.
#ifndef GAME_GAMESERVER_GUNNERSEATCHAINFIX_H
#define GAME_GAMESERVER_GUNNERSEATCHAINFIX_H

namespace dice {
namespace hfe {
namespace gunner_seat_chain_fix {

inline bool& enabledStorage()
{
    static bool enabled = true;
    return enabled;
}

// True while the seat chain fix is on.
inline bool enabled() { return enabledStorage(); }

inline void setEnabled(bool enabled) { enabledStorage() = enabled; }

} // namespace gunner_seat_chain_fix
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_GUNNERSEATCHAINFIX_H
