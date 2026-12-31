// [CHOSEN, not recovered] dx12-enhanced: the scene depth as a texture, and the effects that read it (branch ce/feature/dx12-enhanced-depth). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
//
// The renderer draws the scene with the automatic depth buffer of the device, which no shader can read. While one of the switches below is on, this file gives
// the renderer a depth buffer of the same size that is also a texture (D3D9 format INTZ, supported by the DX11/DX12 layer), and takes it back when all are off.
//   openbf2.gfx.enhanced.ssao   contact shadow (openbf2_gtao.fx, tier 2020 and 2026)
//   openbf2.gfx.enhanced.dof    very light depth of field (openbf2_dof.fx, tier 2020 and 2026)
//   openbf2.gfx.enhanced.softParticles   soft smoke (OpenBF2_SoftSmoke.hlsli in the particle shader; Geom/EnhancedTextures.cpp hands the depth over)
//   openbf2.gfx.enhanced.sunHaze   warmer fog towards the sun (openbf2_sunhaze.fx, tier 2020 and 2026)
//   openbf2.gfx.enhanced.volumetricFog   light, shade and beams in the fog (openbf2_fogvolume.fx, tier 2020 and 2026). Built 2026-12-23 (x64), this form not yet seen in the game
//   openbf2.gfx.enhanced.bounceLight   light from one surface to the next, corners, short sun shadows of small things (openbf2_bounce.fx, "2026 realistic" only). Built 2026-12-23 (x64), this form not yet seen in the game
//   openbf2.gfx.enhanced.handShade   the weapon throws shadows on itself (openbf2_handdepth.fx and OpenBF2_HandShade.hlsli, "2026 realistic" only). Built 2026-12-23 (x64), this form not yet seen in the game
//   openbf2.gfx.enhanced.waterDepthColor   water gets darker with its depth (the same picture, OpenBF2_WaterDepth.hlsli). Built 2026-12-23 (x64), this form not yet seen in the game
//   openbf2.gfx.enhanced.waterMirror   calm water mirrors its banks (openbf2_watersource.fx and OpenBF2_WaterMirror.hlsli, tier 2020 and 2026). Built 2026-12-23 (x64), this form not yet seen in the game
//   openbf2.gfx.enhanced.streetMirror   windows, roads and metal mirror the street (the picture of the water mirror, one frame old, and OpenBF2_StreetMirror.hlsli, "2026 realistic" only). Built 2026-12-23 (x64), this form not yet seen in the game
// Not with D3D9 and not with multisampling: a multisampled depth buffer needs a resolved copy first. All functions: draw thread, or the game thread while no
// draw is under way (the two release calls).
#pragma once

struct IDirect3DSurface9;
struct IDirect3DBaseTexture9;

namespace dice { namespace hfe { namespace dx9rend {

struct EngineTexture;
class Effect;

/// A smaller world picture for more frames per second (openbf2.gfx.enhanced.fsrMode with FSR on, or openbf2.gfx.enhanced.temporalScale with temporalAA). Called by postProductionPrepare before it selects the scene target:
/// decides if the next draw stage draws the world into the smaller target. mainPicture: false for pictures inside the game such as the spawn map, which always have full size.
void enhancedSmallSceneBegin(bool mainPicture);
/// End of the draw stage, when nothing reads the lists of its frame any more and none of the next frame is recorded: takes the new size into use for the next frame. So the lists of a frame, its scene
/// target and its depth buffer always have one size, also when a switch changes while the game runs.
void enhancedSmallSceneEnd();
/// That target from there until enhancedDrawTemporal has made the full-size picture, else 0. rendererPostSceneTexture() hands it to all passes.
EngineTexture* enhancedSmallScene();

/// The lens of a picture in picture scope: a second view of the world, drawn inside the draw stage of the main view, after its world and before the first person weapon (PipScope.h). Between Begin and End all passes and all shaders of the
/// world work for the lens: rendererPostSceneTexture() is `colour`, the readable depth is `depth`, the shift of temporal anti-aliasing is off, the textures of the passes are a second set, and what
/// does not belong into a lens (first person weapon, depth of field, older frames) does nothing. So the lens calls the same passes in the same order as the main view.
/// Before Begin the caller has selected the two targets, the render view of the lens (its viewport has the size of `colour`) and the depth surface that rendererDepthStencilSurface() returns.
/// colour: format of enhancedSceneFormat(), another size than the scene. depth: INTZ of the same size, 0 = no pass that reads the depth. Draw thread only. False: nothing has changed, do not call End.
bool enhancedLensBegin(EngineTexture* colour, EngineTexture* depth);
/// The render view and the targets of the main view are selected again.
void enhancedLensEnd();
/// Where the lens lies in the main picture of this draw stage, before the first person weapon is drawn, in every frame that shows one: middle from the top left and radius, in pixels of
/// rendererPostSceneTexture(). overWeapon: it is drawn on top of the weapon. The older frames of temporalAA and FSR have the wrong distance there, so they are left out.
void enhancedLensDisc(float x, float y, float radius, bool overWeapon);
/// Just before the disc itself is drawn, at any place where round passes are drawn too (after enhancedJitterPause). FSR takes the shift of the frame out of every pixel, so for FSR the disc must have
/// it, or the lens would shake by half a pixel. With temporalAA the lens is taken as it is, so there it has none. The next enhancedJitterResume or enhancedJitterEnd ends it.
void enhancedLensDiscShift();
/// Start of the draw stage, before the first clear of the frame: takes the readable depth buffer into use or out of use as the switches ask.
void enhancedSceneDepthBeginFrame();
/// Before the renderer gives up its depth-stencil reference (render path change, lost device): gives it its own one back and frees the texture.
void enhancedSceneDepthRelease();
/// True when the scene of this frame has a readable depth.
bool enhancedSceneDepthReady();
/// "2026 realistic" only: two effects must not count the same light twice. True while the volumetric fog draws the glow round the sun: the warm haze, the sun
/// rays of the bloom and the halo in the sky then stay away.
bool enhancedFogOwnsGlow();
/// ... and the view that begins now is one that the fog pass draws. False for a picture of another size (camera screens): its land keeps the plain fog of the map, so its smoke, water and
/// sky must do the same. Ask only at the start of a view.
bool enhancedFogDrawsView();
/// ... that the glare is drawn over, from a scene that keeps light above white: fire may be brighter than white then.
bool enhancedGlareDrawsView();
/// ... true while the contact shadow or the bounce light darkens the corners: the extra contrast of the baked sky light and the local contrast then stay away.
bool enhancedContactOwnsCorners();
/// The readable depth of the scene for shaders that draw INTO the scene, 0 when there is none for the current view. No reference is counted.
/// params: projection m22, m32 (view z = m32 / (depth - m22)), width, height.
IDirect3DBaseTexture9* enhancedSceneDepthSource(float params[4]);

/// The depth of the world without the grass, for the contact shadow and the bounce light (openbf2.gfx.enhanced.grassShade): after the plants, just before the grass. One full-screen draw,
/// none when both are off. Draw lists may still be recorded meanwhile: it makes nothing new and draws only with what the passes below have made in an earlier frame.
void enhancedKeepDepthBeforeGrass(bool grassFollows);
/// The world just before the grass, half size, colour in rgb and distance along the view in a: the foot of the grass takes the colour of the ground from it (openbf2.gfx.enhanced.grassBlend).
/// Drawn in the call above. 0 when there is none for the current view (switch off, first frames). No reference is counted; it is made and freed as the depth is.
/// params: strength 0..1, width, height, 0.
IDirect3DBaseTexture9* enhancedGrassGround(float params[4]);
/// True when the grass has to be drawn after the colours of the ground and the roads, not between the light and the colours of the ground as the original does (grassBlend). Ask once a frame, on the thread that draws.
bool enhancedGrassAfterGround();
/// Contact shadow: after the solid world, the sky and the fog pass; before decals, smoke, water, glass and the first person weapon. The scene must be drawn into
/// the scene target (post-processing active).
void enhancedDrawContactShadow();
/// Bounce light: at the same place, INSTEAD of the contact shadow (call it first). True when it was drawn: then the contact shadow must not be drawn, both darken the corners.
bool enhancedDrawBounceLight();
/// Warm haze: at the same place, after the contact shadow. Changes only the colour that the fog already gave to the pixels, never the amount of fog.
void enhancedDrawSunHaze();
/// Volumetric fog: at the same place, after the warm haze. Changes the light of the fog, never the amount of fog.
void enhancedDrawVolumetricFog();
/// After the passes above, before anything else is drawn into the scene.
void enhancedDrawWorldEnd();
/// The picture that calm water mirrors and that lies under it: just before the water queue. Copies the scene and its distances into a half-size texture; the scene itself does not change.
void enhancedDrawWaterSource();
/// That texture, 0 when there is none for the current view (switch off, first frame). No reference is counted; it is made and freed as the depth is.
/// values: rows x, y, w of the view-projection for column vectors, then strength of the mirror, width, height of the texture, 1 = colour by depth.
IDirect3DBaseTexture9* enhancedWaterSource(float values[16]);
/// The picture of the frame before, for windows, roads and metal (openbf2.gfx.enhanced.streetMirror, "2026 realistic"), for puddles (wetGround) and for the short shadows of lamps (lampContact), and the rows of the camera that it was drawn with; the rest as above.
IDirect3DBaseTexture9* enhancedStreetSource(float (&values)[28]);
/// Smooth edges over time (openbf2.gfx.enhanced.temporalAA, openbf2_taa.fx, tier 2026). Begin: just after the clear of the scene; from there on each draw of the world and of the first
/// person weapon is shifted by a part of a pixel, another part in each frame. Pause and Resume: round passes in between. End: after the weapon, before nametags and HUD.
/// Call them always: they do nothing when Begin did nothing.
void enhancedJitterBegin();
void enhancedJitterPause();
void enhancedJitterResume();
void enhancedJitterEnd();
/// Keeps the distances of the world for enhancedDrawTemporal, before the depth is cleared for the first person weapon.
void enhancedKeepWorldDepth();
/// Puts this frame and the ones before together, also for things that move: the shader finds their movement in the pictures. After the first person weapon, before the passes of postProductionFinish. Does nothing when Begin did nothing in this frame.
void enhancedDrawTemporal();
/// True when that was drawn in this frame: the polish pass then leaves most of the edges alone.
bool enhancedTemporalDrawn();
/// The distances of the first person weapon or the cockpit: after their solid parts, when the depth was cleared before them. Copies them into a texture for the next frame; the scene does not change.
void enhancedKeepHandDepth();

/// The weapon as the eye sees it while the player aims: the front sight is sharp, the rest gets softer towards the eye (openbf2.gfx.enhanced.sightBlur). First call: at the place of enhancedKeepHandDepth, after it. Second
/// call, afterGlass: when the glass of the weapon is drawn too, for weapons that show a flat picture of the sight.
void enhancedDrawSightBlur(bool afterGlass);
/// The glass of red dot sights and of scopes that magnify (openbf2.gfx.enhanced.redDotGlass and scopeGlass). Right after each call of enhancedDrawSightBlur: false = before the glass of the weapon, true = after it.
void enhancedDrawSightGlass(bool afterGlass);
/// That texture, 0 when there is none (switch off, first frame, no first person pass in the last frame). No reference is counted; it is made and freed as the depth is.
/// values: tangent of half the field of view across and up, strength, height of a texel as a share of the picture;
/// then three rows of four: from the camera of now to the camera of that picture, for things that stand still in the own vehicle. The same place when the player is on foot or has just changed the seat.
IDirect3DBaseTexture9* enhancedHandDepth(float values[16]);
/// Any thread: a first person mesh with a field of view of its own (a weapon, not a cockpit) is drawn in this frame. The depth buffer does not tell which projection it was drawn with.
void enhancedNoteOwnView();
/// Hot air over fires, explosions, barrels and engines (openbf2.gfx.enhanced.heatHaze): just before the smoke of the barrels, so that walls and the weapon in the hands are not bent.
/// It also reads the notes about hot barrels, so call it always.
void enhancedDrawHeatHaze();
/// True when that function draws the hot air of this frame: then the pass after the first person weapon (PostProductionFrameWork.cpp) must not draw it again.
bool enhancedHeatHazeHasDepth();
/// Fills all constants of openbf2_heathaze.fx but the pictures. False when there is nothing to draw. aspect = width / height, seconds = a clock for the movement.
bool enhancedHeatHazeValues(Effect* effect, float aspect, float seconds);
/// Shock waves of explosions and the dust that they throw up (openbf2.gfx.enhanced.shockwave): just before the hot air.
void enhancedDrawShockwave();
/// True when that function draws the waves of this frame. Else the pass after the first person weapon calls the one below, without depth and without dust.
bool enhancedShockwaveHasDepth();
/// The target must be selected. False when there was nothing to draw.
bool enhancedDrawShockwaveFlat(EngineTexture* picture);
/// Metal that glows (openbf2.gfx.enhanced.barrelGlow). own = false: with the call above. own = true: after the solid parts of the first person weapon, when the depth holds only that.
void enhancedDrawBarrelGlow(bool own);
/// Smoke of overheated barrels (openbf2.gfx.enhanced.barrelSmoke, "2026 realistic" only): just before the depth of field. Does nothing while no barrel smokes.
void enhancedDrawBarrelSmoke();
/// Light that the air bends (openbf2.gfx.enhanced.bulletWake, groundHeat and heatMirage): just before the shock wave. Does nothing while no bullet of the own player flies and no ground is warm.
void enhancedDrawAir();
/// Depth of field: after the last effect of the scene, before the depth clear for the first person weapon.
void enhancedDrawDepthOfField();

/// PostProductionFrameWork.cpp: the D3DFORMAT that the scene target must have now: 8 bits as in the original game, or half float (openbf2.gfx.enhanced.floatScene, DX11/DX12 without multisampling).
unsigned int enhancedSceneFormat();

/// BF2Render.cpp: puts `surface` into the renderer's depth-stencil reference (+0x770) and returns the old one. No reference is counted: the caller hands
/// one over and gets one back.
IDirect3DSurface9* rendererExchangeDepthStencilSurface(IDirect3DSurface9* surface);

} } }
