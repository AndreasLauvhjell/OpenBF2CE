// Path: [CHOSEN] beside BF2Render.cpp, its only per-frame caller.
// [CHOSEN, not recovered] Boxed free aim from the hip (client only). The soldier camera stays the
// aim, so shots, prediction and the server are unchanged; only the rendered view lags behind the
// aim inside a box. Off while zoomed, in vehicles, outside first person and when not alive.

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

// Console: renderer.freeAim, renderer.freeAimYaw and renderer.freeAimPitch. The box sizes are the
// largest angle in degrees from the middle of the screen to the aim, sideways and up/down.
void  setEnabled(int enabled);
int   getEnabled();
void  setBoxYaw(float degrees);
float getBoxYaw();
void  setBoxPitch(float degrees);
float getBoxPitch();

// Takes the aim camera of this frame, turns it into the camera to render, and publishes the offset
// for the first-person view. Call once per rendered frame, before the view matrix is set.
// player must not be null; dt is the frame time in seconds.
void apply(world::IPlayer& player, dx9rend::IRenderer& renderer, Mat4& camera, float dt);

// Drops the offset: for frames that do not render the local player's camera.
void reset();

// True while the rendered view may differ from the aim.
bool isActive();

} // namespace freeaim
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // GAME_MAIN_BF2FREEAIM_H
