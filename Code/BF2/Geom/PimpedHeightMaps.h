// [CHOSEN, not recovered] Height maps for walls and ground (openbf2.gfx.pimped.parallax, branch ce/feature/dx12-pimped). The shader side is OpenBF2_Parallax.hlsli.
//
// A height map belongs to a normal map: <normal map>_h.dds beside it (DXT5, height in the alpha channel, white = high), and one line in heightmaps.csv:
//   <name of the normal map without path and extension>,<full height / width of one tile>
// An archive made for the objects of the expansion brings a table of its own: the expansion has other textures under some of the same names.
// The ground has no normal maps: there the name of the detail map is used in both places.
// Only listed files are opened. Without the table, or with the switch off when a level loads, nothing is opened and every wall is drawn as before.
#pragma once
#include "MeshTemplate.h"
#include <string>

namespace dice { namespace hfe { namespace geom {

// Gives the wall material the height map of its normal map (material.normalMap must be set). Called when a static mesh material gets its textures (loading thread or
// game thread, like every texture of the material); no Direct3D call. The holder takes its own reference, as for the other textures of the block.
void pimpedBindHeightMap(RaMaterialParameters& material);

// Ground layers. The height map is found by the detail map of the layer, so the code that draws the ground needs no change.
// `handle` = the counted TEXLAYER3 parameter of the ground effect. Gives back a handle that is used and released in the same way and also sets the height map of the layer, or says
// that it has none. It hands the size of the detail map over too, for closeDetail. With Direct3D 9 it gives `handle` back.
void* pimpedGroundLayerHandle(void* handle, void* effect);
void pimpedGroundHeightLoad(const void* texture, const std::string& detailMap); // level load, after the detail map of the layer; `texture` = the EngineTexture of it
void pimpedGroundHeightsClear();                                                // before the detail maps are released or loaded again

// Size of a texture as one number for the shaders (openbf2.gfx.pimped.closeDetail, OpenBF2_CloseDetail.hlsli): a quarter of the width + 4096 * a quarter of the height.
// 0 = no texture, or a size that does not fit in this: the shader leaves the surface as it is.
float pimpedSizeCode(const void* engineTexture);

// A picture of the roads of the map or of the sky. `handle` = the counted TEXLAYER parameter of the effect, `semantic` = the float of the shader that takes the size. Gives back a handle that is
// used and released in the same way and also sets the size of the picture (pimpedSizeCode). With Direct3D 9 it gives `handle` back.
void* pimpedSizedLayerHandle(void* handle, void* effect, const char* semantic);

// Shared with PimpedSurface.cpp.
std::string pimpedBaseName(const std::string& path);                            // small letters, no path, no extension
bool pimpedReadText(const char* enginePath, std::string& out);                  // a whole file out of the mounted archives
void pimpedDropReference(dx9rend::EngineTexture* texture);                      // gives back the reference that textureManagerGetTexture took

} } }
