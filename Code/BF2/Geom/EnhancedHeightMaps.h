// [CHOSEN, not recovered] What the 2026 shaders add to the height maps of the renderer (HeightMaps.h: the files, their format, loading, walls, vehicles, ground, roads): the switch
// openbf2.gfx.enhanced.parallax, deeper sandbags, ground without a pattern that repeats, and the size of pictures. The shader side is OpenBF2_Parallax.hlsli.
#pragma once
#include "HeightMaps.h"
#include "MeshTemplate.h"
#include <string>

namespace dice { namespace hfe { namespace geom {

// Gives the wall material the height map of its normal map (material.normalMap must be set). Called when a static mesh material gets its textures (loading thread or
// game thread, like every texture of the material); no Direct3D call. The holder takes its own reference, as for the other textures of the block.
void enhancedBindHeightMap(RaMaterialParameters& material);

// Walls of sandbags get a deeper relief. Their height map was worked out from the normal map, and that one is flat for sacks: 2 cm between the belly of a sack and the joint. Real ones have about 4.
// Called after enhancedBindHeightMap, with the name of the static mesh.
void enhancedDeepenHeightMap(RaMaterialParameters& material, const std::string& meshName);

// Ground layers: groundLayerHandle of HeightMaps.h, and the way in which the layer may be moved (below).
void* enhancedGroundLayerHandle(void* handle, void* effect);
void enhancedGroundHeightLoad(const void* texture, const std::string& detailMap); // level load, after the detail map of the layer; `texture` = the EngineTexture of it
void enhancedGroundHeightsClear();                                                // before the detail maps are released or loaded again

// Ground without a pattern that repeats (openbf2.gfx.enhanced.groundTiling, OpenBF2_GroundPattern.hlsli). The shader cuts the ground in cells, and each cell shows another part of the texture.
// common/groundpattern.csv says for each texture (name without path and extension, comma, mode) what is allowed: "full" = move and turn, "shift" = only move, "off" = nothing (rows of a field, wheel tracks, paving).
// A texture that is not in the list lies still, so the ground of other mods is never spoilt. enhancedGroundHeightLoad reads the line of a detail map.
// The map of the level that is seen from far away: <level>_lowdetailtexture, or lowdetailtexture for all levels.
void enhancedFarMapLoad(const std::string& levelPath, const std::string& farMap); // level load, after the far map
bool enhancedFarMapMoves();

// A picture of the sky. `handle` = the counted TEXLAYER parameter of the effect, `semantic` = the float of the shader that takes the size. Gives back a handle that is
// used and released in the same way and also sets the size of the picture (textureSizeCode). With Direct3D 9 it gives `handle` back.
void* enhancedSizedLayerHandle(void* handle, void* effect, const char* semantic);

// Roads: roadHeightLoad of HeightMaps.h, when the switch parallax is on.
void enhancedRoadHeightLoad(const void* texture, const std::string& picture);

// The names that the other files of the 2026 shaders use for the common functions of HeightMaps.h.
inline float enhancedSizeCode(const void* engineTexture) { return textureSizeCode(engineTexture); }
inline std::string enhancedBaseName(const std::string& path) { return textureBaseName(path); }
inline std::string enhancedStem(const std::string& path) { return textureStem(path); }
inline bool enhancedReadText(const char* enginePath, std::string& out) { return readMountedText(enginePath, out); }
inline void enhancedDropReference(dx9rend::EngineTexture* texture) { dropTextureReference(texture); }

} } }
