// [CHOSEN, not recovered] dx12-pimped: the scene depth as a texture, and the effects that read it (branch ce/feature/dx12-pimped-depth). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-pimped.md.
//
// The renderer draws the scene with the automatic depth buffer of the device, which no shader can read. While one of the switches below is on, this file gives
// the renderer a depth buffer of the same size that is also a texture (D3D9 format INTZ, supported by the DX11/DX12 layer), and takes it back when all are off.
//   openbf2.gfx.pimped.ssao   contact shadow (openbf2_gtao.fx, tier 2020 and 2026)
//   openbf2.gfx.pimped.dof    very light depth of field (openbf2_dof.fx, tier 2020 and 2026)
//   openbf2.gfx.pimped.softParticles   soft smoke (OpenBF2_SoftSmoke.hlsli in the particle shader; Geom/PimpedTextures.cpp hands the depth over)
//   openbf2.gfx.pimped.sunHaze   warmer fog towards the sun (openbf2_sunhaze.fx, tier 2020 and 2026)
//   openbf2.gfx.pimped.volumetricFog   light, shade and beams in the fog (openbf2_fogvolume.fx, tier 2020 and 2026). Not built yet
//   openbf2.gfx.pimped.bounceLight   light from one surface to the next, corners, short sun shadows of small things (openbf2_bounce.fx, "2026 realistic" only). Not built yet
//   openbf2.gfx.pimped.handShade   the weapon throws shadows on itself (openbf2_handdepth.fx and OpenBF2_HandShade.hlsli, "2026 realistic" only). Not built yet
//   openbf2.gfx.pimped.waterDepthColor   water gets darker with its depth (the same picture, OpenBF2_WaterDepth.hlsli). Not built yet
//   openbf2.gfx.pimped.waterMirror   calm water mirrors its banks (openbf2_watersource.fx and OpenBF2_WaterMirror.hlsli, tier 2020 and 2026). Not built yet
//   openbf2.gfx.pimped.streetMirror   windows, roads and metal mirror the street (the picture of the water mirror, one frame old, and OpenBF2_StreetMirror.hlsli, "2026 realistic" only). Not built yet
// Not with D3D9 and not with multisampling: a multisampled depth buffer needs a resolved copy first. All functions: draw thread, or the game thread while no
// draw is under way (the two release calls).
#pragma once

struct IDirect3DSurface9;
struct IDirect3DBaseTexture9;

namespace dice { namespace hfe { namespace dx9rend {

struct EngineTexture;

/// A smaller world picture for more frames per second (openbf2.gfx.pimped.temporalScale, needs temporalAA). Called by postProductionPrepare before it selects the scene target:
/// decides if the next draw stage draws the world into the smaller target. mainPicture: false for pictures inside the game such as the spawn map, which always have full size.
void pimpedSmallSceneBegin(bool mainPicture);
/// That target from there until pimpedDrawTemporal has made the full-size picture, else 0. rendererPostSceneTexture() hands it to all passes.
EngineTexture* pimpedSmallScene();
/// Start of the draw stage, before the first clear of the frame: takes the readable depth buffer into use or out of use as the switches ask.
void pimpedSceneDepthBeginFrame();
/// Before the renderer gives up its depth-stencil reference (render path change, lost device): gives it its own one back and frees the texture.
void pimpedSceneDepthRelease();
/// True when the scene of this frame has a readable depth.
bool pimpedSceneDepthReady();
/// "2026 realistic" only: two effects must not count the same light twice. True while the volumetric fog draws the glow round the sun: the warm haze, the sun
/// rays of the bloom and the halo in the sky then stay away.
bool pimpedFogOwnsGlow();
/// ... and the view that begins now is one that the fog pass draws. False for a picture of another size (camera screens): its land keeps the plain fog of the map, so its smoke, water and
/// sky must do the same. Ask only at the start of a view.
bool pimpedFogDrawsView();
/// ... that the glare is drawn over, from a scene that keeps light above white: fire may be brighter than white then.
bool pimpedGlareDrawsView();
/// ... true while the contact shadow or the bounce light darkens the corners: the extra contrast of the baked sky light and the local contrast then stay away.
bool pimpedContactOwnsCorners();
/// The readable depth of the scene for shaders that draw INTO the scene, 0 when there is none for the current view. No reference is counted.
/// params: projection m22, m32 (view z = m32 / (depth - m22)), width, height.
IDirect3DBaseTexture9* pimpedSceneDepthSource(float params[4]);

/// The depth of the world without the grass, for the contact shadow and the bounce light (openbf2.gfx.pimped.grassShade): after the plants, just before the grass. One full-screen draw,
/// none when both are off. Draw lists may still be recorded meanwhile: it makes nothing new and draws only with what the passes below have made in an earlier frame.
void pimpedKeepDepthBeforeGrass(bool grassFollows);
/// Contact shadow: after the solid world, the sky and the fog pass; before decals, smoke, water, glass and the first person weapon. The scene must be drawn into
/// the scene target (post-processing active).
void pimpedDrawContactShadow();
/// Bounce light: at the same place, INSTEAD of the contact shadow (call it first). True when it was drawn: then the contact shadow must not be drawn, both darken the corners.
bool pimpedDrawBounceLight();
/// Warm haze: at the same place, after the contact shadow. Changes only the colour that the fog already gave to the pixels, never the amount of fog.
void pimpedDrawSunHaze();
/// Volumetric fog: at the same place, after the warm haze. Changes the light of the fog, never the amount of fog.
void pimpedDrawVolumetricFog();
/// After the passes above, before anything else is drawn into the scene.
void pimpedDrawWorldEnd();
/// The picture that calm water mirrors and that lies under it: just before the water queue. Copies the scene and its distances into a half-size texture; the scene itself does not change.
void pimpedDrawWaterSource();
/// That texture, 0 when there is none for the current view (switch off, first frame). No reference is counted; it is made and freed as the depth is.
/// values: rows x, y, w of the view-projection for column vectors, then strength of the mirror, width, height of the texture, 1 = colour by depth.
IDirect3DBaseTexture9* pimpedWaterSource(float values[16]);
/// The picture of the frame before, for windows, roads and metal (openbf2.gfx.pimped.streetMirror, "2026 realistic"), and the rows of the camera that it was drawn with; the rest as above.
IDirect3DBaseTexture9* pimpedStreetSource(float values[16]);
/// Smooth edges over time (openbf2.gfx.pimped.temporalAA, openbf2_taa.fx, tier 2026). Begin: just after the clear of the scene; from there on each draw of the world and of the first
/// person weapon is shifted by a part of a pixel, another part in each frame. Pause and Resume: round passes in between. End: after the weapon, before nametags and HUD.
/// Call them always: they do nothing when Begin did nothing.
void pimpedJitterBegin();
void pimpedJitterPause();
void pimpedJitterResume();
void pimpedJitterEnd();
/// Keeps the distances of the world for pimpedDrawTemporal, before the depth is cleared for the first person weapon.
void pimpedKeepWorldDepth();
/// Puts this frame and the ones before together, also for things that move: the shader finds their movement in the pictures. After the first person weapon, before the passes of postProductionFinish. Does nothing when Begin did nothing in this frame.
void pimpedDrawTemporal();
/// True when that was drawn in this frame: the polish pass then leaves most of the edges alone.
bool pimpedTemporalDrawn();
/// The distances of the first person weapon or the cockpit: after their solid parts, when the depth was cleared before them. Copies them into a texture for the next frame; the scene does not change.
void pimpedKeepHandDepth();
/// That texture, 0 when there is none (switch off, first frame, no first person pass in the last frame). No reference is counted; it is made and freed as the depth is.
/// values: tangent of half the field of view across and up, strength, height of a texel as a share of the picture.
IDirect3DBaseTexture9* pimpedHandDepth(float values[4]);
/// Any thread: a first person mesh with a field of view of its own (a weapon, not a cockpit) is drawn in this frame. The depth buffer does not tell which projection it was drawn with.
void pimpedNoteOwnView();
/// Depth of field: after the last effect of the scene, before the depth clear for the first person weapon.
void pimpedDrawDepthOfField();

/// PostProductionFrameWork.cpp: the D3DFORMAT that the scene target must have now: 8 bits as in the original game, or half float (openbf2.gfx.pimped.floatScene, DX11/DX12 without multisampling).
unsigned int pimpedSceneFormat();

/// BF2Render.cpp: puts `surface` into the renderer's depth-stencil reference (+0x770) and returns the old one. No reference is counted: the caller hands
/// one over and gets one back.
IDirect3DSurface9* rendererExchangeDepthStencilSurface(IDirect3DSurface9* surface);

} } }
