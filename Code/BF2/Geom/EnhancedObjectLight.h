// [CHOSEN, not recovered] openbf2.gfx.enhanced.objectLight ("2026 realistic"): new light maps for walls, roofs and bridges, ray traced beforehand. Own feature, no part of the original game.
//
// A page of the new light maps takes the place of the page of the original game: the same texture slot, another place in the page. So a mesh needs no more textures or constants than before.
// Files, from a mounted archive (format: docs/bf2ce/dx12-enhanced.md):
//   objects/lightmaps-new/<level>.objmaps.csv       one line for each light map of the original level: mesh, key, place in the world, new page, place in the new page
//   objects/lightmaps-new/<level>_objlight-K.dds    page K, BC3 or BC7: alpha = part of the sun, green = part of the sky, red = lamps,
//                                                  blue = root of the light that comes back from ground and walls (brightness)
//   objects/lightmaps-new/<level>_objlightold-K.dds    not needed: page K once more with the red of the original light maps, for the live switch tracedLamps (night levels, column `lamps_traced`)
//   objects/lightmaps-new/<level>.objbreak          the light round a thing that is destroyed, see EnhancedObjectBreak.h
// Read when a level loads. A mesh that the table does not name keeps its light map of the original game.
#pragma once

#include <string>

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

// objectName = "<mesh>=<key>=<x>=<y>=<z>", the name in the atlas of the level. offset = width, height, u and v of its place. True = `offset` and `texture` are those of the new page, and the caller owns
// one reference to it. The width is then NEGATIVE: that tells the shader what the channels mean (OpenBF2_ObjectLight.hlsli). A NEGATIVE height: green is the root of the light of the sky (column `sky_root` of the table is 1). Under the LoadLock of StaticMesh::loadLightmap.
bool enhancedObjectLight(const std::string& objectName, float offset[4], dx9rend::EngineTexture*& texture);

// The light that a full blue stands for on this level, column `bounce_scale` of the table; 1 = sun and sky on open level ground. 0 = the pages have no such light. Any thread.
float enhancedObjectBounce();

// openbf2.gfx.enhanced.tracedLamps, for pages whose red was traced with the cones of the lamps (column `lamps_traced` of the table is 1). Changes the pages when the switch has changed and the level has both sets.
// True = the red that is drawn now is the traced one, so the shader must not take the cones into account again. Draw thread, before the draws of a frame.
bool enhancedObjectLampsTraced();

} } }
