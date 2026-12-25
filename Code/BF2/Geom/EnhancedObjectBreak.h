// [CHOSEN, not recovered] Part of openbf2.gfx.enhanced.objectLight ("2026 realistic"): what happens to the baked light when a bridge or a fence is destroyed. Own feature, no part of the original game.
//
// The new light maps (EnhancedObjectLight.h) and the ground shadows (EnhancedRealLight.h) are baked with everything whole. The wreck has light maps of its own, but the shade of the whole thing would stay
// on the ground and on the walls next to it. objects/lightmaps-new/<level>.objbreak holds the light of these places without the thing, in tiles of 64 x 64 texels. They go into the textures when the thing is
// destroyed, and the old ones come back when it is repaired. A few tiles per picture, so that a large bridge does not stop the game.
// Only things with a second geometry for the wreck (StaticMesh::setGeom). A thing that the game hides when it is destroyed leaves its shade behind.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

// "<mesh>=<x>=<y>=<z>" in small letters, and the numbers of the objects with this name in the .objbreak file.
typedef std::unordered_map<std::string, std::vector<int>> EnhancedBreakNames;

// A level has new light maps. `pages` stay with the caller, who calls enhancedBreakClear before it lets them go. Without the file nothing changes when a thing is destroyed.
void enhancedBreakLevel(const std::string& level, const std::string& file, const EnhancedBreakNames& names, dx9rend::EngineTexture* const* pages, int pageCount);
void enhancedBreakClear();

// A level starts to load: everything is whole again. The same level can come twice in a row, and then its files are not read anew. Any thread.
void enhancedBreakNewLevel();

// A mesh with more than one geometry got another one. objectName as in enhancedObjectLight: its key is 10 or more for a wreck. Any thread; keeps only the name.
void enhancedBreakState(const std::string& objectName);

// Once per view: writes the tiles that wait. ground = the map of enhancedGroundShadow or 0, groundSerial = another number each time that map was read from the file, groundSkip = enhancedGroundShadowSkip. Draw thread.
void enhancedBreakUpdate(dx9rend::EngineTexture* ground, unsigned int groundSerial, int groundSkip);

} } }
