// [CHOSEN, not recovered] Own feature, no part of the original game: smoke and dust throw a soft shadow of the sun (openbf2.gfx.enhanced.smokeShade, "2026 realistic", needs bounceLight 1, off by default).
//
// In the original the smoke of a burning tank or of a bomb leaves the ground under it in full sun. Here the living pictures of each particle system are put together to a few soft clouds, and the last draw of
// openbf2_bounce.fx asks for each pixel how much of them lies between it and the sun. Only the light of the sun gets less, never that of the sky. No picture of the world is drawn again.
//
// A cloud is a ball that gets thinner from its middle outwards. The shader gives it a lumpy edge (OpenBF2_SmokeShade.hlsli), so that the shadow has the shape of smoke.
//
// The same clouds throw dark rays in the fog and dust behind them (openbf2.gfx.enhanced.smokeAir, needs volumetricFog 1): openbf2_fogvolume.fx, one answer for each cloud and pixel of the half-size target.
//
// Threads: enhancedSmokeShadeUpdate runs in the update of the particles, which can run beside the draw thread; enhancedSmokeShades runs on the draw thread.
#pragma once
#include <vector>

namespace dice { namespace hfe { namespace geom {

bool enhancedSmokeShadeWanted();

/// One soft cloud. `thick` = sum over its pictures of thickness * square metres, `middle` in the world, `wide` = square of its size (variance along one axis, square metres).
struct SmokeCloud { float middle[3]; float wide; float thick; };

/// All clouds of this moment.
void enhancedSmokeShadeUpdate(const std::vector<SmokeCloud>& clouds);

/// So many clouds go to the shader. When there are more, the ones that matter least at the camera fade out, so nothing jumps.
constexpr unsigned int kSmokeShades = 64;
/// most: no more than this. balls: four numbers each, middle relative to the camera and 1 / (2 * wide). thick: thickness through the middle. Returns how many there are.
unsigned int enhancedSmokeShades(const float (&camera)[3], float (&balls)[kSmokeShades * 4], float (&thick)[kSmokeShades], unsigned int most = kSmokeShades);

} } }
