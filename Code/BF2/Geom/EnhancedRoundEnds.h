// [CHOSEN, not recovered] openbf2.gfx.enhanced.roundEnds: the short ends of sandbag walls look round. The mesh has a flat face there that cuts through the middle of the bags, so
// the shader bends the normal outwards inside the part of the texture that the face uses (OpenBF2_RoundEnds.hlsli). No part of the original game.
//
// Table objects/roundends.csv, from a mounted archive, one line for each end; a material can have two lines:
//   <name of the static mesh, small letters>,<material number in the mesh file>,<u of one edge>,<u of the other edge>
// u is the raw texture coordinate of the detail texture, as the mesh file has it (not wrapped).
#pragma once

#include <string>

namespace dice { namespace hfe { namespace geom {

// True = the material has a row. `ranges` = u0 and u1 of the first end and of the second; u0 < u1, both 0 where there is no second. Any thread. False with the switch off, with Direct3D 9, and for a material that
// is not in the table. Read when a level loads. The rows are measured on the first level of detail; the others can have other coordinates and material numbers.
bool enhancedRoundEnd(const std::string& meshName, unsigned int material, float (&ranges)[4]);

} } }
