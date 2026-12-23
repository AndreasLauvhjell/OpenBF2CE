// [CHOSEN, not recovered] openbf2.gfx.enhanced.objectLight ("2026 realistic"): new light maps for walls, roofs and bridges, ray traced beforehand. Own feature, no part of the original game.
//
// A page of the new light maps takes the place of the page of the original game: the same texture slot, another place in the page. So a mesh needs no more textures or constants than before.
// Files, from a mounted archive (format: docs/bf2ce/dx12-enhanced.md):
//   objects/lightmaps-new/<level>.objmaps.csv       one line for each light map of the original level: mesh, key, place in the world, new page, place in the new page
//   objects/lightmaps-new/<level>.objlight-K.dds    page K, BC3: alpha = part of the sun, green = part of the sky, red = lamps
// Read when a level loads. A mesh that the table does not name keeps its light map of the original game.
#pragma once

#include <string>

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

// objectName = "<mesh>=<key>=<x>=<y>=<z>", the name in the atlas of the level. offset = width, height, u and v of its place. True = `offset` and `texture` are those of the new page, and the caller owns
// one reference to it. The width is then NEGATIVE: that tells the shader what the channels mean (OpenBF2_ObjectLight.hlsli). Under the LoadLock of StaticMesh::loadLightmap.
bool enhancedObjectLight(const std::string& objectName, float offset[4], dx9rend::EngineTexture*& texture);

} } }
