// Path: [CHOSEN] beside BF2Render.cpp, its only per-frame caller.
// [CHOSEN, not recovered] Free aim from the hip (client only). The soldier camera stays the aim, so
// shots, prediction and the server are unchanged; only the rendered view differs from the aim. The
// held weapon's FreeAimComp sets the outline (box or ellipse) the aim is kept in, and cameraShare,
// the part of the mouse movement the view takes while the aim is inside it. At the outline the view
// takes all of it. A weapon without the component has no free aim. Off while zoomed or sprinting,
// in vehicles, outside first person and when not alive.

#ifndef GAME_MAIN_BF2FREEAIM_H
#define GAME_MAIN_BF2FREEAIM_H

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace world { class IPlayer; }
namespace dx9rend { class IRenderer; }

namespace freeaim {

// The client's switch, off by default. Console: openbf2.renderer.freeAim, or renderer.freeAim.
void setEnabled(int enabled);
int  getEnabled();

// Takes the aim camera of this frame, turns it into the camera to render, and publishes the offset
// for the first-person view. Call once per rendered frame, before the view matrix is set.
// player must not be null; dt is the frame time in seconds.
void apply(world::IPlayer& player, dx9rend::IRenderer& renderer, Mat4& camera, float dt);

// Drops the offset: for frames that do not render the local player's camera.
void reset();

// The client's crosshair choice, off by default. Console: openbf2.hud.freeAimCrosshair. 1: the hip
// crosshair of a free aim weapon follows the aim; 0: it is hidden.
void setCrosshair(int enabled);
int  getCrosshair();

// True while the hip crosshair at the screen centre may not match the aim.
bool isActive();

// Where the aim is on the screen in this frame: x from -1 (left edge) to 1 (right edge), y from -1
// (bottom) to 1 (top); 0, 0 is the middle, and so is every frame without free aim.
void aimOnScreen(float& x, float& y);

} // namespace freeaim
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // GAME_MAIN_BF2FREEAIM_H
