// [CHOSEN, not recovered] openbf2.perf.cache.terrainlayers: the colour passes of the ground, layer by layer.
//
// Retail (Terrain::drawFinal, QuadPatch::drawFinal) takes one patch after the other and draws all its layers: the effect changes its pass for each layer of each patch, and each
// node of the quad tree is a draw. Here the order is one layer after the other, with all patches of that layer: the pass changes once per layer, the draws in between differ only in
// textures, buffers, two constants and index range (what a draw run can hand on, RendDX9/DrawRun.h), and nodes whose indices follow each other are one draw.
//
// The picture is the same. The layers are added (ONE, ONE) without a depth write on top of the depth of pass 0, so their order does not count; the under water layer, the only one
// that is blended over the others, comes after them as in retail; nodes and patches do not cover the same pixel. In a target with 16 bit floats the last bit of a sum can differ.

#ifndef GEOM_TERRAINLAYERDRAW_H
#define GEOM_TERRAINLAYERDRAW_H

namespace dice {
namespace hfe {
namespace geom {

class Terrain;

/// Draws the colour passes of all visible patches. The technique has begun and the ground's vertex declaration is bound.
/// False: nothing was drawn, the caller draws patch by patch (switch off, low quality, or one of the debug flags of the retail draw is set).
bool terrainDrawLayers(Terrain& terrain);

/// Counts for the stage report (BF2_STAGETIMES, QuadPatch.cpp).
void terrainStatsAdd(unsigned int patches, unsigned int ranges);

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_TERRAINLAYERDRAW_H
