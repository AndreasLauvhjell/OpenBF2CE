// [CHOSEN, not recovered] OpenBF2 picture-in-picture (PiP) sniper scope prototype, BF2.exe side.
//
// No retail image has this; the issue discussion of the approach is still pending, so it must not
// go into an upstream pull request as it stands. Design: META/notes/graphics/pip-scope-prototype.md
// (outside the repository). The renderer side is RendDX9/PipScope.h.
//
// openbf2.renderer.pipScope 1 and a zoomed local first-person weapon listed in
// openbf2.renderer.pipScopeWeapons (DefaultZoomComp::changeZoom / reset report every zoom change):
// BF2Render::render (BF2.exe 0x453270; getFov at 0x45337F, setAdjustedFov at 0x453398) keeps the
// main world view at the base FOV and publishes the zoomed view's vertical FOV to RendDX9
// (openbf2.renderer.pipScopeZoomFov), which draws it as a lens. IPlayer::setFov and the player's
// FOV are left alone: the dedicated server uses that FOV for ghost priority (ELF
// ServerConnection::getRelevantObjects 0x08089440) and Soldier::getMouseSpeedMod scales the look
// speed with it (ELF 0x081AF610). Weapons not in the list (iron sights) keep the vanilla zoom.
// A list entry with /lod0 makes DefaultZoomComp::setZoomLod (BF2.exe 0x606980) keep the weapon's
// 3D model instead of its zoom LOD (for weapons whose zoom LOD is a 2D overlay).
//
// Client image only; the definitions are in Game/Main/BF2Render.cpp.

#ifndef GAME_MAIN_PIPSCOPELINK_H
#define GAME_MAIN_PIPSCOPELINK_H

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include <string>

namespace dice {
namespace hfe {

struct Mat4;
namespace world { class IPlayer; }

// Read from RendDX9's openbf2.renderer.pipScope / pipScopeMainFov console bindings; false / 0 while
// RendDX9 is not loaded.
bool  pipScopeGetEnabled();
float pipScopeGetMainFov();             // degrees, 0 = the camera's own FOV

// The local first-person weapon's zoom changed: `zoomed` is the new state, `weaponTemplate` the
// firearm's template name. Decides whether the lens is shown and publishes the entry's radius.
void  pipScopeOnZoomChange(bool zoomed, const std::string& weaponTemplate);

// True while the zoomed weapon's list entry carries /lod0.
bool  pipScopeForcesLod0();

// The field of view (radians, as IPlayer::getFov) the main world view is drawn with: the wide one
// while a lens shows, otherwise `playerFov`. Free aim scales its zoomed box with it.
float pipScopeShownFov(float playerFov);

// True while the lens shows and openbf2.renderer.pipScopeFollowModel is on.
bool  pipScopeFollowsModel();

// The local soldier's first-person weapon has its pose for this frame; `weapon` and `eye` are the
// weapon's and the camera's matrices, both relative to the soldier. Moves the lens with the scope of
// the animated model. Only while pipScopeFollowsModel.
void  pipScopeOnWeaponPosed(const world::IPlayer* player, bool firing, const Mat4& weapon,
                            const Mat4& eye);

} // namespace hfe
} // namespace dice

#endif // !DEDICATED

#endif // GAME_MAIN_PIPSCOPELINK_H
