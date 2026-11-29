// [CHOSEN, not recovered] Admin free camera (OpenBF2 personal mod, no upstream issue).
//
// A dead or not yet spawned player whose name is on the server's admin list can switch to a free
// flying camera with the client console command `openbf2.freecam`, and stays in it until the same
// command turns it off or the player spawns. While it is on:
//   - the camera flies freely at once (no corpse trace), also when sv.allowFreeCam is 0;
//   - the HUD does not open the spawn menu by itself, and the spawn group is cleared once so the
//     server does not spawn the player; the normal spawn-menu key still opens it;
//   - the mouse wheel (PINextItem / PIPrevItem, the inputs the retail demo camera uses for its
//     wheel) changes the flying speed, and the ground clamp is off.
//
// Transport: the client sends retail's ToggleFreeCameraEvent (game event 40, no payload). Retail
// lets any client toggle its own free camera with it; the OpenBF2 server instead hands the request
// to handleServerRequest, which accepts it only for an admin who is dead. The result reaches the
// client as the player's replicated free-camera flag (Player state bit 0x8000), so a vanilla
// client never sends the event and a vanilla server keeps its retail toggle.
//
// Server setting: openbf2.sv.adminFreecam "Name1;Name2" (semicolon separated player names, exact
// match after trimming spaces and tabs, empty = nobody).

#ifndef GAME_GAMELOGIC_ADMINFREECAMERA_H
#define GAME_GAMELOGIC_ADMINFREECAMERA_H

#include <string>

namespace dice {
namespace hfe {

namespace io { class PlayerInput; }
namespace world { class IPlayer; }

namespace admin_freecam {

// The server's admin list, as typed (openbf2.sv.adminFreecam).
const std::string& adminList();
void setAdminList(const std::string& names);

// True when the name matches one entry of the admin list exactly, ignoring spaces and tabs at either
// end of both.
bool isAdminName(const std::string& name);

// Server: a ToggleFreeCameraEvent from this player. Turns the admin camera on or off, or refuses
// (logged to stderr) when the player is not an admin or is alive.
void handleServerRequest(world::IPlayer* player);

// True while this player flies the admin camera. On the server: an accepted request whose free
// camera flag is still set, for a dead player. On a client: only for the local player, after
// `openbf2.freecam`, once the server's flag has arrived, while dead.
bool isActive(world::IPlayer* player);

// The flying speed multiplier for this player's admin camera (1 = retail speeds). Reads the
// mouse wheel from this input first; one step per wheel notch.
float updateSpeed(world::IPlayer* player, const io::PlayerInput& input);

// Client: the `openbf2.freecam` console command.
void consoleToggle();

} // namespace admin_freecam

} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_ADMINFREECAMERA_H
