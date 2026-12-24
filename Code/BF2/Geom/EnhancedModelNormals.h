// [CHOSEN, not recovered] openbf2.gfx.enhanced.modelNormals: normal maps for hand weapons and wrecks that have a picture of one in the game files but do not name it in the model. Own feature, no part of
// the original game.
//
// Table objects/modelnormals.csv, from a mounted archive: <name of the colour map without path and extension>,<path of the normal map as the game opens it>
// Such a material gets the shader variant of the original game with a normal map, and a height map too when heightmaps*.csv has one (switch parallax).
// Table objects/normals-turned.csv: <name of a normal map without path and extension>,r
// Some normal maps of vehicles were made with red the other way round, so light from the left falls on what looks to the right. The shader turns red back for the names in this table.
#pragma once

#include <string>

namespace dice { namespace hfe { namespace geom {

// diffuseMap = path of the colour map of a material without a normal map. True = `normalMap` is the path of the one to use. Any thread. False with the switch off, with Direct3D 9, and for a name that is not
// in the table. The caller must know that the model has tangents.
bool enhancedModelNormalMap(const std::string& diffuseMap, std::string& normalMap);

// True for a normal map of the second table, under the same switch.
bool enhancedNormalMapTurned(const std::string& normalMap);

// A line "<name>,h" in the same table: parts of the normal map lean the wrong way (red, green or both), and the height map of parallax says which way is right.
bool enhancedNormalMapFromHeight(const std::string& normalMap);

} } }
