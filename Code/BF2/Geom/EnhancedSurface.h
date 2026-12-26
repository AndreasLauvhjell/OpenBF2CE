// [CHOSEN, not recovered] Roughness and metal of the materials (openbf2.gfx.enhanced.surface). The shader side is OpenBF2_Surface.hlsli.
//
// The values come from a table made from the material ids of the original collision meshes (tools/gfx11/enhanced-shaders/gen-surface.py): objects/surface.csv
//   <name of the detail or colour texture without path and extension>,<roughness 0.05..1>,<metal 0..1>,<1 = there is a map>
// A texture that holds several materials has a small map too: <path of the texture without extension>_rm.dds beside it, or objects/surface/<name>_rm.dds, red = roughness, green = metal,
// same coordinates as the texture. A map beside the texture needs no line in the table and wins over the other one.
// The table is read once. A texture without a line and without a map keeps the highlight of the shader as it was.
#pragma once
#include "MeshTemplate.h"

namespace dice { namespace hfe { namespace geom {

// Gives the material its values. detailMap (houses) or diffuseMap (vehicles, houses without a detail texture) must be set. Loading thread or game thread, no Direct3D call.
// Also the size of the texture for closeDetail (enhancedSizeCode), with or without the switch: normalMap of a house, diffuseMap of a vehicle, as the shader reads them.
void enhancedBindSurface(RaMaterialParameters& material);

// Between two levels: looks for the maps beside the textures again, because a level can bring files of its own (client_dx12.zip).
void enhancedSurfaceNewLevel();

// Fills in the size of the texture if it is still missing. While a level loads the engine reads the pictures last, after the materials are made, so the call above does not know the size then.
// Called at the first draw of a material with a shader (applyStreams). Costs one compare when the size is known.
void enhancedSurfaceSize(RaMaterialParameters& material);

} } }
