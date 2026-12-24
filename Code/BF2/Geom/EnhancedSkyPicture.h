// [CHOSEN, not recovered] The sky of the level with its clouds as a picture for everything that mirrors it (switch openbf2.gfx.enhanced.skyMirror, zip "2026 realistic"): own feature, no part of the
// original game. Off by default. It takes the place of the reflection maps of the original game (Envmaps, Water/envmap.dds). Written 2026-12-24, not built and not seen in the game.
#pragma once

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

/// Draws the picture when it is older than a quarter of a second. Draw thread, inside the scene, before the world.
void enhancedSkyPictureDraw();
/// The picture for the shaders, 0 = switch off, no sky, or not drawn yet. Draw thread. It belongs to this module and changes only in the call above and in Release.
const dx9rend::EngineTexture* enhancedSkyPicture(float (&values)[4]);
/// Lost device, change of the render path.
void enhancedSkyPictureRelease();

} } }
