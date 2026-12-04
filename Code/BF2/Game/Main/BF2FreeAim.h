// Path: [CHOSEN] beside BF2Render.cpp, its only per-frame caller.
// [CHOSEN, not recovered] Boxed free aim from the hip (client only). The soldier camera stays the
// aim, so shots, prediction and the server are unchanged; only the rendered view lags behind the
// aim inside a shape (box or ellipse) that can differ per weapon. Off while zoomed, in vehicles,
// outside first person and when not alive.

#ifndef GAME_MAIN_BF2FREEAIM_H
#define GAME_MAIN_BF2FREEAIM_H

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "../../Math/Mat4.h"

#include <string>

namespace dice {
namespace hfe {
namespace world { class IPlayer; }
namespace dx9rend { class IRenderer; }

namespace freeaim {

// The outline the aim is kept in, seen from the middle of the screen.
enum AimShape
{
    AimShapeBox,                // rectangle: each axis is limited on its own
    AimShapeEllipse             // ellipse with the two limits as half axes; a circle when they match
};

// [CHOSEN, not recovered] The free aim settings of one weapon. This is a client-side profile, not an
// engine object component: no template, tweak or server data is involved.
struct FreeAimComp
{
    AimShape shape;
    float    yawLimit;          // largest angle sideways from the middle of the screen, degrees (0..30)
    float    pitchLimit;        // largest angle up or down, degrees (0..30)
    float    zoomTime;          // seconds the view takes to reach the aim when zooming; negative in
                                // a weapon profile means "as the default profile"
};

// The switch and the default profile, used by every weapon without a profile of its own.
// Console: openbf2.renderer.freeAim, .freeAimShape ("box", "ellipse" or "circle"), .freeAimYaw,
// .freeAimPitch and .freeAimZoomTime. The old names renderer.freeAim, renderer.freeAimYaw and
// renderer.freeAimPitch set the same values.
void        setEnabled(int enabled);
int         getEnabled();
void        setShape(const std::string& name);      // an unknown name is ignored
std::string getShape();
void        setYawLimit(float degrees);
float       getYawLimit();
void        setPitchLimit(float degrees);
float       getPitchLimit();
void        setZoomTime(float seconds);             // 0..2; 0 moves the view at once
float       getZoomTime();

// Gives one weapon its own profile, replacing an earlier one. weapon is the weapon's template name,
// matched without regard to case. A negative pitchLimit means "same as yawLimit"; a negative
// zoomTime means "as the default profile". Limits of 0 turn free aim off for the weapon.
// Console: openbf2.renderer.freeAimWeapon <weapon> <shape> <yaw> [pitch] [zoomTime].
// Returns a line describing the stored profile, or why nothing was stored.
std::string setWeaponProfile(const std::string& weapon, const std::string& shape, float yawLimit,
                             float pitchLimit, float zoomTime);

// Takes the aim camera of this frame, turns it into the camera to render, and publishes the offset
// for the first-person view. Call once per rendered frame, before the view matrix is set.
// player must not be null; dt is the frame time in seconds.
void apply(world::IPlayer& player, dx9rend::IRenderer& renderer, Mat4& camera, float dt);

// Drops the offset: for frames that do not render the local player's camera.
void reset();

// True while the hip crosshair at the screen centre may not match the aim.
bool isActive();

} // namespace freeaim
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // GAME_MAIN_BF2FREEAIM_H
