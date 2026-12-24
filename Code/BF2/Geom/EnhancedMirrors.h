// [CHOSEN, not recovered] Pictures of the surroundings from about a hundred places of a level, for shiny things (switch openbf2.gfx.enhanced.localMirror, zip "2026 realistic"): own feature, no part of
// the original game. Off by default.
// The original game has one reflection map for all things of a level, so shiny metal in a hangar mirrors the open sky. The pictures are worked out beforehand (docs/bf2ce/dx12-enhanced.md) and lie together
// with a list of the places in one texture. The shader finds the pictures near a pixel itself (OpenBF2_LocalMirror.hlsli), so the processor has nothing to do for each object.
#pragma once

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

constexpr int kMirrorFloats = 16;           // OBF2LocalMirror in OpenBF2_LocalMirror.hlsli
// Draw thread. light = the values of enhancedRealSurfaces for this view. 0 and all zero = off, or the level has no file. The texture belongs to this module and changes only in here.
const dx9rend::EngineTexture* enhancedMirrors(const float* light, float (&values)[kMirrorFloats]);

} } }
