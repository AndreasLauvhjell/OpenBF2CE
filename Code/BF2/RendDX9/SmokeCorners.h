// [CHOSEN, not recovered] openbf2.gfx.smokeCorners: the empty corners of smoke, dust and fire are not drawn. All renderers. Off by default.
//
// A picture of smoke is a square, but the smoke in it is round: about a quarter of the square has alpha 0. The card works out the light of those pixels and then throws them away. Here the texture is
// read once for each cell of it, and the smallest shape with up to eight sides round everything that is not empty is kept. ParticleRendererCorners.inl draws that shape instead of the square.
#pragma once

namespace dice { namespace hfe { namespace dx9rend {

struct EngineTexture;

/// What is left of one picture: a convex shape in its cell of the texture, -1 to 1 from left to right and from top to bottom. No points: the cell is empty.
struct SmokeShape { unsigned int count; float x[8], y[8]; };

/// Draw thread, before the first draw of a frame: reads some of the cells that were asked for since the last call. Without the switch it gives everything back.
void smokeCornersBeginFrame();
/// End of a level, lost device: lets go of the textures.
void smokeCornersRelease();

/// The shape round two cells that are blended. `first` and `second` are the offsets of the particle (32767 = the whole texture), `range` is the size of a cell. `pixels` is the side of the picture on
/// the screen: a small one uses smaller mips, in which the edge of the smoke is wider. False: not known (yet), or not worth the work; then draw the square. Any thread.
bool smokeCornersFind(const EngineTexture* texture, const short first[2], const short second[2], const float range[2], float pixels, SmokeShape& shape);

} } } // namespace dice::hfe::dx9rend
