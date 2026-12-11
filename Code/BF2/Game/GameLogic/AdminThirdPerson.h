// [CHOSEN, not recovered] Admin third person: an OpenBF2 extension, not a recovered Battlefield 2 1.50
// feature. Retail ignores the camera keys while a player is on foot. A player whose name is in the
// server's openbf2.sv.admins (AdminNames.h) or openbf2.sv.adminThirdPerson, both "Name1;Name2", may
// use them there too (PICameraMode1..4 and PIToggleCameraMode). The client console command
// openbf2.thirdperson presses the normal camera key, so no new network message exists; the server
// decides and the view mode comes back in the player
// state, as it does in vehicles. The retail rules for each view mode still apply (the camera template
// must allow it, and third person needs sv.allowExternalViews 1).

#ifndef GAME_GAMELOGIC_ADMINTHIRDPERSON_H
#define GAME_GAMELOGIC_ADMINTHIRDPERSON_H

#include <string>

namespace dice {
namespace hfe {

namespace io { class PlayerInput; }
namespace world { class IPlayer; }

namespace admin_third_person {

// Server: the feature's own name list. With it and openbf2.sv.admins empty (the default) the
// behaviour is retail.
const std::string& adminList();
void setAdminList(const std::string& names);

// Server: true when this input holds a camera key and the player's name is in either list.
bool allowsCameraKeys(world::IPlayer* player, const io::PlayerInput& input);

// Client: the openbf2.thirdperson command. It only queues a key press for the next input sample.
void consoleToggle();

// Client: writes a queued press into this tick's input: the chase camera key from first person,
// the first person key from any other view.
void applyQueuedKey(world::IPlayer* local, io::PlayerInput& input);

} // namespace admin_third_person
} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_ADMINTHIRDPERSON_H
