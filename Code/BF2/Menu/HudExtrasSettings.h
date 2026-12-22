// [CHOSEN, not recovered] Live switches for the three hud-extras behaviours. Not recovered Battlefield 2
// 1.50 code. Each switch is a client console property of the object `openbf2` (bound in
// Game/Main/OpenBF2HudExtrasConsole.cpp). Default is on; off gives the retail behaviour exactly.
//
//   openbf2.hud.squad.vehicleIcon      a passenger shows his vehicle's icon in the squad list, and a
//                                      picked passenger lights up his vehicle on the map
//   openbf2.hud.map.newPlayerBlink     a newly picked player blinks fast white on the map for 2 s
//   openbf2.hud.chat.commanderOnlyYellow  yellow chat name only for the own team's commander
#ifndef BF2_MENU_HUDEXTRASSETTINGS_H
#define BF2_MENU_HUDEXTRASSETTINGS_H

namespace dice {
namespace hfe {
namespace menu {
namespace hud_extras {

bool passengerVehicleIcon();
void setPassengerVehicleIcon(bool on);

bool newPlayerBlink();
void setNewPlayerBlink(bool on);

bool commanderOnlyYellow();
void setCommanderOnlyYellow(bool on);

} // namespace hud_extras
} // namespace menu
} // namespace hfe
} // namespace dice

#endif
