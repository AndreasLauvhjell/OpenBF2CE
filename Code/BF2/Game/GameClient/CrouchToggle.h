// [CHOSEN, not recovered] Crouch toggle for the local human player. Not a Battlefield 2 1.50
// feature; retail crouch is hold-only. Client images only.
//
// Soldier::updateSoldierPose takes "crouch held" from the PICrouch input every tick. With the
// setting on, one press of the crouch key latches that input on, and the next press releases it.
// The latch writes PICrouch (and its mapping bit) into the sampled PlayerInput before
// GameClient::sampleLocalInput packs it, so client prediction and the action sent to the server
// both carry "crouch held". The server needs no change, and a retail server sees normal input.
//
// The latch resets when the local soldier changes (respawn, level load), when the player is dead or
// has no soldier, in a vehicle, on a prone press (PILie), on a jump press (PIAction), and when the
// setting is turned off.
//
// Setting: openbf2.controls.crouchToggle 0/1 (default 0 = retail hold behaviour),
// Game/Main/OpenBF2CrouchToggleConsole.cpp.

#ifndef GAME_GAMECLIENT_CROUCHTOGGLE_H
#define GAME_GAMECLIENT_CROUCHTOGGLE_H

#if !DEDICATED

namespace dice {
namespace hfe {

namespace io {
class PlayerInput;
}
namespace world {
class IPlayer;
}

namespace crouch_toggle {

bool enabled();
void setEnabled(bool on);

// Called once per sampled tick from GameClient::sampleLocalInput, before the input is packed.
// hasSample is false when no input sample was queued (the input is all zero): the latch is still
// applied then, but no key edge is read, so a held key is not seen as a new press.
void apply(world::IPlayer* local, io::PlayerInput& input, bool hasSample);

} // namespace crouch_toggle
} // namespace hfe
} // namespace dice

#endif // !DEDICATED

#endif // GAME_GAMECLIENT_CROUCHTOGGLE_H
