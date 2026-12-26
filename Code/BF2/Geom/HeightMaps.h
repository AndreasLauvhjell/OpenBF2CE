#ifndef BF2_GEOM_HEIGHTMAPS_H
#define BF2_GEOM_HEIGHTMAPS_H

// [CHOSEN, not recovered] openbf2.gfx.heightMaps, DX11 and DX12: height maps for walls, vehicles, soldiers, ground and roads. This part finds and loads
// them and gives them to the shader. The depth that one sees is made by a shader that reads them; the shaders of the original game do not.
//
// A height map belongs to a texture and lies beside it, in the same folder: <texture>_h.dds (DXT5, height in the alpha channel, white = high).
// The texture is the normal map of a wall, vehicle or soldier, the detail map of a ground layer, or the picture of a road.
// Its height stands beside it too, in <texture>_h.csv:
//   <full height / width of one tile>[,<full height / height of one tile>]        0 to 0.25, for example 0.015
// or, for all textures of a mod in one place, as a line <name of the texture without path and extension>,<full height / width> in heightmaps.csv,
// mounted at Objects or Common. The file beside the texture wins. Without a height the map is not opened.
// Names for shaders:
//   walls, vehicles, soldiers  texture OBF2HeightMap, float4 OBF2HeightParams (full height in u, in v, 1 = there is a height map, 0)
//   ground                     texture : OBF2GROUNDHEIGHTMAP, float4 : OBF2GROUNDHEIGHTPARAMS (the same, w = size of the detail map, textureSizeCode)
//   roads, picture 0 and 1     texture : OBF2ROADHEIGHTMAP0/1, float : OBF2ROADHEIGHT0/1 (0 = flat), float : OBF2ROADSIZE0/1 (textureSizeCode)
// With the switch off when a level loads, or without a file, nothing is opened and everything is drawn as before.

#include "MeshTemplate.h"
#include "../RendDX9/ShaderParameter.h"

#include <atomic>
#include <string>

namespace dice { namespace hfe { namespace geom {

/// Who wants height maps. Each bit is a switch of its own; any one of them is enough.
enum HeightMapUser { HeightMapsByConsole = 1, HeightMapsByShaders = 2 };
std::atomic<int>& heightMapUsers();
void setHeightMapUser(HeightMapUser user, bool on);
/// True with DX11 or DX12 and at least one user.
bool heightMapsOn();

/// Small letters, no path, no extension.
std::string textureBaseName(const std::string& path);
/// The path as it is, without extension: the maps beside a texture start with it.
std::string textureStem(const std::string& path);
/// Reads a whole file out of the mounted archives. False when it is missing or empty.
bool readMountedText(const char* enginePath, std::string& out);
/// True when the file is in a mounted archive or on the disk.
bool mountedFileExists(const std::string& enginePath);
/// Gives back the reference that textureManagerGetTexture took.
void dropTextureReference(dx9rend::EngineTexture* texture);
/// Size of a texture as one number for shaders: a quarter of the width + 4096 * a quarter of the height. 0 = no texture, or a size that does not fit.
float textureSizeCode(const void* engineTexture);

/// Gives a material the height map of its normal map (material.normalMap must be set). Called when a material gets its textures, on the loading or
/// the game thread. No Direct3D call. The holder takes a reference of its own.
void bindHeightMap(RaMaterialParameters& material);

/// Level load, after the detail map of a ground layer. `texture` = its EngineTexture.
void groundHeightLoad(const void* texture, const std::string& detailMap);
/// Before the detail maps are released or loaded again. The heights beside the textures are read again after it.
void groundHeightsClear();
/// `handle` = the counted parameter TEXLAYER3 of the ground effect. Gives back a handle that is used and released in the same way and sets the height
/// map of the layer too. With Direct3D 9 it gives `handle` back.
void* groundLayerHandle(void* handle, void* effect);

/// Level load, once for each picture of each kind of road. `picture` = its file.
void roadHeightLoad(const void* texture, const std::string& picture);
/// Before the road gives the picture back, once for each load.
void roadHeightRelease(const void* texture);
/// As groundLayerHandle, for picture 0 or 1 of the roads.
void* roadLayerHandle(void* handle, void* effect, int picture);

} } }

#endif
