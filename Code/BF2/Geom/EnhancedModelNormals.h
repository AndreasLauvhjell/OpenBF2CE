// [CHOSEN, not recovered] openbf2.gfx.enhanced.modelNormals: normal maps for hand weapons and wrecks that have a picture of one in the game files but do not name it in the model. Own feature, no part of
// the original game.
//
// Table objects/modelnormals.csv, from a mounted archive: <name of the colour map without path and extension>,<path of the normal map as the game opens it>
// Such a material gets the shader variant of the original game with a normal map, and a height map too when heightmaps*.csv has one (switch parallax).
#pragma once

#include <string>

namespace dice { namespace hfe { namespace geom {

// diffuseMap = path of the colour map of a material without a normal map. True = `normalMap` is the path of the one to use. Any thread. False with the switch off, with Direct3D 9, and for a name that is not
// in the table. The caller must know that the model has tangents.
bool enhancedModelNormalMap(const std::string& diffuseMap, std::string& normalMap);

} } }
