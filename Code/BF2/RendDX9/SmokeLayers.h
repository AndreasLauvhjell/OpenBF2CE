// [CHOSEN, not recovered] openbf2.gfx.smokeLayers: thick smoke without the light of pictures that nobody can see. The two small targets of tools/gfx11/enhanced-shaders/OpenBF2_SmokeLayers.hlsli and the
// change to them and back. ParticleRendererFast.inl draws. Off by default, DX11 and DX12, needs the shaders of 2020 or later.
//
// The pictures can be recorded in a DrawList and played on a drawing context, so all calls here go into the list too. What they need is looked up when the list plays.
#pragma once

namespace dice { namespace hfe { namespace dx9rend {

class ShaderParameter;

/// Draw thread, before the first draw of a frame: makes the targets while the switch is on. They stay until smokeLayersRelease.
void smokeLayersBeginFrame();
/// Lost device, change of the render path: frees the targets.
void smokeLayersRelease();

/// The two parameters of the effect of the particles, OBF2SmokeLayers and OBF2SmokeLayersMap.
struct SmokeLayersParameters { ShaderParameter* numbers; ShaderParameter* map; };

/// Before the measurement: selects the first target, empty. Without targets the shaders draw nothing until smokeLayersUse, and the draw after it is the usual one.
void smokeLayersMeasure(const SmokeLayersParameters& parameters);
/// After it: selects the second target. The next draw finds the first slice that nobody sees.
void smokeLayersFind(const SmokeLayersParameters& parameters);
/// Back to the target, the depth buffer and the viewport from before smokeLayersMeasure. The next draws use the answer.
void smokeLayersUse(const SmokeLayersParameters& parameters);
/// After the pictures: the other draws with this effect do not use it.
void smokeLayersEnd(const SmokeLayersParameters& parameters);

// openbf2.gfx.smokeLightMap: the light of each picture of smoke once in a small square of one texture (OpenBF2_SmokeLightMap.hlsli). It takes the same two parameters, so it and smokeLayers do not go together.

/// Side of a square in texels for so many pictures, 0 = there is no texture, or there are too many pictures. Ask in the frame that draws.
unsigned int smokeLightMapSquare(unsigned int pictures);
/// Before the first draw: selects the texture with the light.
void smokeLightMapWrite(const SmokeLayersParameters& parameters, unsigned int square);
/// After it: back to the target, the depth buffer and the viewport from before. The next draws read the light. Ends with smokeLayersEnd.
void smokeLightMapUse(const SmokeLayersParameters& parameters, unsigned int square);

} } } // namespace dice::hfe::dx9rend
