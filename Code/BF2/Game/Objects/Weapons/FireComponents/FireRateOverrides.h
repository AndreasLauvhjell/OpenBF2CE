// [CHOSEN, not recovered] Live fire-rate changes and the openbf2.stats.fireRate overlay. Not
// recovered Battlefield 2 1.50 behaviour; it builds on the exact fire rate (ExactFireRate.h) and the
// per-entry rates of the fire-rate list (FireCompTemplate.h, ObjectTemplate.fire.fireRateRoundsPerMinute).
//
// openbf2.sv.fireRate <weapon> <rpm> [target] changes the rate of one weapon template on the server
// while the game runs. target: all (default, the template's roundsPerMinute for every mode), single,
// burst, auto (every list entry of that mode), or a list position 1..n (one entry, for example the
// second automatic mode). openbf2.sv.fireRateReset <weapon|all> restores the loaded rates.
//
// The server keeps every change as an ordered list per weapon name and replays it onto the live
// template whenever a fire component reads its rate (refresh), so a template that is loaded again
// (a new map) gets the change too. The server sends each change to OpenBF2 clients as
// MSG_FIRERATE_SET (Game/Common/OpenBF2Channel.h): after the welcome (a reset first, then every
// change) and to every peer at once. A client keeps the server's list until it leaves the server.
// A listen host applies the server list once; its client side ignores the copies.
//
// A fire-rate list that holds one mode twice (two automatic rates) switches by list position
// (FireComp::switchFireRate). Retail sends only the 2-bit mode value, so the server tells the other
// clients the position of that player's weapon with MSG_FIRERATE_MODE. A client that joins later
// sees the first entry of that mode until the player switches again.
//
// openbf2.stats.fireRate 1 (client) shows the local player's weapon, mode, list entry, set rate and
// the rate measured from the ticks and from the wall clock of the shots it fired.

#ifndef GAME_OBJECTS_WEAPONS_FIRECOMPONENTS_FIRERATEOVERRIDES_H
#define GAME_OBJECTS_WEAPONS_FIRECOMPONENTS_FIRERATEOVERRIDES_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace world { class FireComp; }
namespace firerateoverrides {

// ---- Server (dedicated server and listen host) ----

// openbf2.sv.fireRate: returns a one-line result for the console.
std::string serverSetCommand(std::string weapon, int roundsPerMinute, std::string target);
// openbf2.sv.fireRateReset <weapon|all>: returns a one-line result for the console.
std::string serverResetCommand(std::string weapon);
// Sends a reset and every current change to one connection (after its welcome).
void serverSendAll(int connectionId);

// ---- Both sides ----

// openbf2.fireRateInfo <weapon>: the fire-rate list, each entry's rate and the active changes.
std::string infoCommand(std::string weapon);
// Replays the changes for this component's weapon onto its template (cheap when there are none).
void refresh(const world::FireComp& component);
// A fire-mode switch of this component. The server tells other clients the list entry when the
// list holds one mode twice.
void noteLocalSwitch(const world::FireComp& component);
// A round fired: fireTick and the tick the component may fire again (openbf2.stats.fireRate).
void noteShot(const world::FireComp& component, unsigned int fireTick, unsigned int completeTick);

// ---- Client ----

// MSG_FIRERATE_SET / MSG_FIRERATE_MODE arrived. payload is the 52-byte event buffer.
void clientHandleSet(const void* payload);
void clientHandleMode(const void* payload);
// Left the server: restore every weapon the server changed.
void clientReset();

// openbf2.stats.fireRate 0/1: 1 starts measuring the local player's shots.
bool statsOverlay();
void setStatsOverlay(bool on);
// The measurement text, one string per line; empty when openbf2.stats.fireRate is 0.
void collectStatsLines(std::vector<std::string>& out);
// openbf2.fireRateStats: the same lines as one text, for the console (no on-screen overlay in this tree).
std::string statsCommand();

} // namespace firerateoverrides
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_FIRECOMPONENTS_FIRERATEOVERRIDES_H
