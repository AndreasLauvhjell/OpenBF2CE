// [CHOSEN, not recovered] Height maps for walls and ground (openbf2.gfx.pimped.parallax, branch ce/feature/dx12-pimped). The shader side is OpenBF2_Parallax.hlsli.
//
// A height map belongs to a normal map: <normal map>_h.dds beside it (DXT5, height in the alpha channel, white = high), and one line in heightmaps.csv:
//   <name of the normal map without path and extension>,<full height / width of one tile>
// With the expansion the table is heightmaps-xpack.csv: it has other textures under the same names.
// The ground has no normal maps: there the name of the detail map is used in both places.
// Only listed files are opened. Without the table, or with the switch off when a level loads, nothing is opened and every wall is drawn as before.
#pragma once
#include "MeshTemplate.h"
#include <string>

namespace dice { namespace hfe { namespace geom {

// Gives the wall material the height map of its normal map (material.normalMap must be set). Called when a static mesh material gets its textures (loading thread or
// game thread, like every texture of the material); no Direct3D call. The holder takes its own reference, as for the other textures of the block.
void pimpedBindHeightMap(RaMaterialParameters& material);

// Ground layers. `record` = the TerrainDetailTexture of the layer; it is only a key and is never read.
void pimpedGroundHeightLoad(const void* record, const std::string& detailMap);  // level load, after the detail map of the layer
void pimpedGroundHeightsClear();                                                // before the records are deleted or loaded again
// Draw: gives the ground effect (Terrain::m_effect) the height map of the layer, or says that it has none. Goes through the engine's shader parameters like every other value
// of the layer, so it is recorded and replayed with them. One flag test while no level had a height map.
void pimpedGroundHeightSet(void* effect, const void* record);

} } }
