// [CHOSEN, not recovered] Height maps for walls and ground (openbf2.gfx.enhanced.parallax, branch ce/feature/dx12-enhanced). The shader side is OpenBF2_Parallax.hlsli.
//
// A height map belongs to a normal map: <normal map>_h.dds beside it (DXT5, height in the alpha channel, white = high). Its height stands beside it too, in <normal map>_h.csv:
//   <full height / width of one tile>[,<full height / height of one tile>]
// or, for all textures of a mod in one place, as a line in heightmaps.csv:
//   <name of the normal map without path and extension>,<full height / width of one tile>
// An archive made for the objects of the expansion brings a table of its own: the expansion has other textures under some of the same names.
// The ground has no normal maps: there the name of the detail map is used in both places.
// Without the height a map is not opened. Without the files, or with the switch off when a level loads, nothing is opened and every wall is drawn as before.
#pragma once
#include "MeshTemplate.h"
#include <string>

namespace dice { namespace hfe { namespace geom {

// Gives the wall material the height map of its normal map (material.normalMap must be set). Called when a static mesh material gets its textures (loading thread or
// game thread, like every texture of the material); no Direct3D call. The holder takes its own reference, as for the other textures of the block.
void enhancedBindHeightMap(RaMaterialParameters& material);

// Walls of sandbags get a deeper relief. Their height map was worked out from the normal map, and that one is flat for sacks: 2 cm between the belly of a sack and the joint. Real ones have about 4.
// Called after enhancedBindHeightMap, with the name of the static mesh.
void enhancedDeepenHeightMap(RaMaterialParameters& material, const std::string& meshName);

// Ground layers. The height map is found by the detail map of the layer, so the code that draws the ground needs no change.
// `handle` = the counted TEXLAYER3 parameter of the ground effect. Gives back a handle that is used and released in the same way and also sets the height map of the layer, or says
// that it has none. It hands the size of the detail map over too, for closeDetail. With Direct3D 9 it gives `handle` back.
void* enhancedGroundLayerHandle(void* handle, void* effect);
void enhancedGroundHeightLoad(const void* texture, const std::string& detailMap); // level load, after the detail map of the layer; `texture` = the EngineTexture of it
void enhancedGroundHeightsClear();                                                // before the detail maps are released or loaded again

// Ground without a pattern that repeats (openbf2.gfx.enhanced.groundTiling, OpenBF2_GroundPattern.hlsli). The shader cuts the ground in cells, and each cell shows another part of the texture.
// common/groundpattern.csv says for each texture (name without path and extension, comma, mode) what is allowed: "full" = move and turn, "shift" = only move, "off" = nothing (rows of a field, wheel tracks, paving).
// A texture that is not in the list lies still, so the ground of other mods is never spoilt. enhancedGroundHeightLoad reads the line of a detail map.
// The map of the level that is seen from far away: <level>_lowdetailtexture, or lowdetailtexture for all levels.
void enhancedFarMapLoad(const std::string& levelPath, const std::string& farMap); // level load, after the far map
bool enhancedFarMapMoves();

// Size of a texture as one number for the shaders (openbf2.gfx.enhanced.closeDetail, OpenBF2_CloseDetail.hlsli): a quarter of the width + 4096 * a quarter of the height.
// 0 = no texture, or a size that does not fit in this: the shader leaves the surface as it is.
float enhancedSizeCode(const void* engineTexture);

// A picture of the roads of the map or of the sky. `handle` = the counted TEXLAYER parameter of the effect, `semantic` = the float of the shader that takes the size. Gives back a handle that is
// used and released in the same way and also sets the size of the picture (enhancedSizeCode). With Direct3D 9 it gives `handle` back.
void* enhancedSizedLayerHandle(void* handle, void* effect, const char* semantic);

// Roads. As enhancedSizedLayerHandle, and the effect gets the height map of the picture too: `heightMap` = its texture, `height` = the float with its line in the table (0 = none, the road is flat).
void* enhancedRoadLayerHandle(void* handle, void* effect, const char* size, const char* heightMap, const char* height);
void enhancedRoadHeightLoad(const void* texture, const std::string& picture);     // level load, once for each picture of each kind of road; `picture` = its file
void enhancedRoadHeightRelease(const void* texture);                              // before the road gives the picture back, once for each load

// Shared with EnhancedSurface.cpp.
std::string enhancedBaseName(const std::string& path);                            // small letters, no path, no extension
std::string enhancedStem(const std::string& path);                                // as it is, without extension: <stem>_h.dds and <stem>_rm.dds lie beside the texture
bool enhancedReadText(const char* enginePath, std::string& out);                  // a whole file out of the mounted archives
void enhancedDropReference(dx9rend::EngineTexture* texture);                      // gives back the reference that textureManagerGetTexture took

} } }
