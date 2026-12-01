// [CHOSEN, not recovered] The zoom factor a held breath asks for, shared between the sway component
// and the zoom component: DefaultZoomComp::updateComponent keeps the player's field of view at the
// weapon's zoom factor, and must leave it alone while a hold-breath zoom is on.

#ifndef GAME_OBJECTS_WEAPONS_SWAYCOMPONENTS_SWAYHOLDZOOM_H
#define GAME_OBJECTS_WEAPONS_SWAYCOMPONENTS_SWAYHOLDZOOM_H

namespace dice {
namespace hfe {
namespace world {

// The zoom factor the local player's held breath asks for in the current input tick; 0 when no hold
// asks for one. Defined in DefaultSwayComp.cpp.
float swayHoldZoomFactor();

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_SWAYCOMPONENTS_SWAYHOLDZOOM_H
