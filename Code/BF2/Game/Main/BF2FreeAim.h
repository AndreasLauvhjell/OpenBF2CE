// Path: [CHOSEN] beside BF2Render.cpp, its only per-frame caller.
// [CHOSEN, not recovered] Free aim from the hip (client only). The soldier camera stays the aim, so
// shots, prediction and the server are unchanged; only the rendered view differs from the aim. The
// held weapon's FreeAimComp sets the outline (box or ellipse) the aim is kept in, and cameraShare,
// the part of the mouse movement the view takes while the aim is inside it. At the outline the view
// takes all of it. A weapon without the component has no free aim. Off while sprinting, in vehicles,
// outside first person and when not alive. Zoomed, the weapon's freeAim.ads and ads* values apply
// (openbf2.renderer.freeAimAds 0 turns zoomed free aim off for every weapon).

#ifndef GAME_MAIN_BF2FREEAIM_H
#define GAME_MAIN_BF2FREEAIM_H

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include <string>

#include "../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace world { class IPlayer; }
namespace dx9rend { class IRenderer; }

namespace freeaim {

// The client's switch, off by default. Console: openbf2.renderer.freeAim, or renderer.freeAim.
void setEnabled(int enabled);
int  getEnabled();

// [CHOSEN, not recovered] The client part of the weapon handling presets: still, truefreeaim (also ro2)
// or default. A preset writes the free aim switch and fills the values a weapon's tweak lines did not
// change; every single console value goes back to "the weapon's value". Console: openbf2.weapon.preset.
// setPreset returns false for an unknown name and changes nothing.
bool setPreset(const std::string& name);
const char* presetName();

// Takes the aim camera of this frame, turns it into the camera to render, and publishes the offset
// for the first-person view. Call once per rendered frame, before the view matrix is set.
// player must not be null; dt is the frame time in seconds.
void apply(world::IPlayer& player, dx9rend::IRenderer& renderer, Mat4& camera, float dt);

// Drops the offset: for frames that do not render the local player's camera.
void reset();

// The client's crosshair choice. Console: openbf2.hud.freeAimCrosshair. 1: the hip crosshair of a
// free aim weapon follows the aim; 0: it is hidden; -1 (default): the weapon's freeAim.crosshair.
void setCrosshair(int enabled);
int  getCrosshair();

// Live client values, each its own console command (openbf2.renderer.freeAim<Name>, or
// openbf2.hud.freeAim<Name> for the HUD ones). Below 0 (the default of all but Ads and AdsMinFov)
// the weapon's FreeAimComp value counts. Values out of range are clamped where they are used.
struct Tuning
{
    int   Ads;            // 1 (default): zoomed free aim as each weapon says; 0: off for all
    float AdsYaw;         // degrees, 0..30: zoomed half width as seen at hip view; below 0 weapon
    float AdsPitch;       // degrees, 0..30: zoomed half height, the same way; below 0 weapon
    float AdsShare;       // 0..1: camera share while zoomed; below 0 the weapon's value
    float AdsMinFov;      // radians: zoom steps with a narrower view (scopes) keep the aim centred
    float AdsZoomTime;    // seconds for the view to reach the aim on a free aim zoom; below 0 weapon
    float YawLimit;       // degrees; below 0 the weapon's value
    float PitchLimit;     // degrees; below 0 the weapon's value
    float CameraShare;    // 0..1; below 0 the weapon's value
    int   Shape;          // 0 box, 1 ellipse; below 0 the weapon's value
    float ZoomTime;       // seconds; below 0 the weapon's value
    float SprintTime;     // seconds; below 0 the weapon's value
    int   SprintCenter;   // 0/1: a sprint centres the aim
    int   Rose;           // 0/1: comm roses open around the aim
    int   HitIndicator;   // 0/1: the hit indicator follows the aim
    int   HideSights;     // 0/1: fixed sight pieces are hidden at the hip
    float SwayOnWeapon;      // 0..1: hip sway kept on the weapon; below 0 the weapon's value
    float RecoilOnWeapon;    // 0..1: hip recoil kept on the weapon; below 0 the weapon's value
    float AdsSwayOnWeapon;   // the same, zoomed
    float AdsRecoilOnWeapon; // the same, zoomed
    float RecoilCounter;     // 0..1: mouse against recoil moves the weapon only; below 0 weapon
    int   Bipod;             // 1: free aim stays with a deployed bipod; below 0 the weapon's value
    float AdsRecoilLimit;    // degrees, 0..30: how far recoil may pass the zoomed box; below 0 weapon
};
Tuning& tuning();

// True while the hip crosshair at the screen centre may not match the aim.
bool isActive();

// True while the weapon is zoomed with free aim.
bool isAiming();

// The HUD choices for the weapon of this frame: the console's value, or the weapon's below 0.
bool crosshairFollows();
bool roseFollows();
bool hitFollows();
bool hidesSights();

// Where the aim is on the screen in this frame: x from -1 (left edge) to 1 (right edge), y from -1
// (bottom) to 1 (top); 0, 0 is the middle, and so is every frame without free aim.
void aimOnScreen(float& x, float& y);

} // namespace freeaim
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // GAME_MAIN_BF2FREEAIM_H
