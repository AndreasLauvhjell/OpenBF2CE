// [CHOSEN, not recovered] OpenBF2 graphics multipliers (client only, RendDX9 image).
//
// Every value is a multiplier against the retail "High" value the game would use anyway: 1 gives exactly the
// vanilla behaviour, 2 doubles it. The values come from `mods/<mod>/settings/openbf2-graphics.con` (read at start and
// again on every level load) and can be changed live with `openbf2.gfx.<name>`. The master switch is
// `openbf2.gfx.enabled`. The multipliers are applied AFTER VideoOptions::apply, which writes the retail values
// again at every level load and every video menu change.
//
// Distances beyond the far plane (map GSViewDistance times the view distance slider) have no effect for objects.
// The level based view distance and the slider are never changed here.
//
// Port note: evidence comes from Ghidra checks of retail RendDX9.dll and BF2.exe 1.50; the notes are not in this repository.
// Log: openbf2-gfx.log (BF2_GFX_LOG names another file).

#ifndef RENDDX9_OPENBF2GFXSCALE_H
#define RENDDX9_OPENBF2GFXSCALE_H

namespace dice {
namespace hfe {
namespace dx9rend {
namespace gfx {

// The four sampler groups that read a MAX_ANISOTROPY shader define (terrain, road, static mesh, bundled mesh).
enum AnisoGroup
{
    AnisoTerrain = 0,
    AnisoRoad,
    AnisoStatic,
    AnisoBundled
};

// Reads the settings file when it has not been read yet. Safe to call often.
void ensureLoaded();

// Level load (ECCore id 2): reads the settings file again. The file wins over console values typed before.
void onLevelLoad();

// End of VideoOptions::apply: the retail values are in place; take them as the base and apply the multipliers.
void onVideoOptionsApplied();

// Top of renderFrame: framePending() is a cheap read (a console setter raised the flag, or a watched object is new). Only then
// applyFrame() waits for the render thread and the extract thread, and applies. Frames without a change do not wait.
bool framePending();
void applyFrame();

// True once after a setting changed that only reaches the game through a shader define rebuild (anisotropy).
// The level load arm sets the effect reload flag of VideoOptions when this returns true.
bool consumeShaderDefinesDirty();

// The anisotropy limit one sampler group gets. `deviceMax` is the adapter MaxAnisotropy, `retailClamp` the retail
// limit of the group (2, 4, 2, 4). Without an override the answer is retail's own: min(deviceMax, retailClamp).
int anisotropyLimit(AnisoGroup group, int deviceMax, int retailClamp);

// Undergrowth load: the patch pool radius for the largest grass scale the settings allow. Returns `retailRadius`
// unchanged when grassMult <= 1. Logs the pool size. Capped so the pool stays within a fixed patch count on x86.
int undergrowthPoolRadius(int retailRadius, float viewDistance, float cellSize);

// Decal pool size (retail 2048 records) for openbf2.gfx.decalPoolMult; the pool is built once, at construction.
unsigned int decalPoolCount(unsigned int retailCount);

// Water quality for openbf2.gfx.waterQualityMin: the Terrain video option (1-3) raised to the floor. Floor 0 (default) returns the
// option unchanged.
int waterQuality(int menuQuality);

// Overgrowth outer distance for openbf2.gfx.overgrowthDistMult, applied once when the level's overgrowth loads. Raises the
// view distance (the outer limit), lowers closeDistPercentage by the same factor so the near reach stays, and keeps the cell
// size below the map extent. Multiplier 1 changes nothing.
void overgrowthLoadAdjust(float& viewDistance, float& closeDistPercentage, float extent);

// Particle profile for openbf2.gfx.particle*Mult. Called by ParticleSystemManager::applySettings on a copy of the profile.
// Multiplier 1 leaves every value as it is. The pool counts count only while the pools are not built.
void particleProfileAdjust(float& distanceFactor, float (&lodScales)[3], int& pool04, int& pool08, int& pool0C, int& pool30);

// Terrain texture tile counts per patch (openbf2.gfx.terrainTileNearMult / FarMult). `count` is the value the map file
// gave; the answer is the same value when the multiplier is 1 (exact vanilla), else round(count * mult), at least 1, so
// the texture still repeats a whole number of times per patch and has no seam at the patch edges. Reads the multiplier
// the game thread applied last, so the draw never sees a half-applied change.
float terrainTileNear(float count);
float terrainTileFar(float count);

// Console object registration (openbf2.gfx.*), called next to the renderer console registration.
bool registerConsoleObjects();
bool unregisterConsoleObjects();

} // namespace gfx
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_OPENBF2GFXSCALE_H
