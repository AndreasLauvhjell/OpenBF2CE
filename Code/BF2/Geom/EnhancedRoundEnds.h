// [CHOSEN, not recovered] openbf2.gfx.enhanced.roundEnds: the short ends of sandbag walls look round. The mesh has a flat face there that cuts through the middle of the bags, so
// the shader bends the normal outwards inside the part of the texture that the face uses (OpenBF2_RoundEnds.hlsli). No part of the original game.
//
// Table objects/roundends.csv, from a mounted archive, one line for each material:
//   <name of the static mesh, small letters>,<material number in the mesh file>,<u of one edge>,<u of the other edge>
// u is the raw texture coordinate of the detail texture, as the mesh file has it (not wrapped).
#pragma once

#include <string>

namespace dice { namespace hfe { namespace geom {

// True = the material has a row; u0 < u1. Any thread. False with the switch off, with Direct3D 9, and for a material that is not in the table. Read when a level loads.
bool enhancedRoundEnd(const std::string& meshName, unsigned int material, float& u0, float& u1);

} } }
