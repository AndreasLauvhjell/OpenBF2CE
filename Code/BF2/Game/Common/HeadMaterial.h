// [CHOSEN, not recovered] The headshot test shared by the client's kill feed lines and the server's kill
// record. A headshot is a killing hit on the surface material named Human_head, which the soldier head capsules
// use. It is looked up by name, so a mod that renumbers its materials still matches.
#ifndef GAME_COMMON_HEADMATERIAL_H
#define GAME_COMMON_HEADMATERIAL_H

#include <string>

#include "../../Physics/MaterialManager.h"

namespace dice {
namespace hfe {

namespace world { extern IBase* materialManager; }   // Core/Globals.cpp, a MaterialManager

// material is the surface material of the hit, as KilledByData +4 carries it; 0xFFFF (explosions) is no hit
// on a surface. False before the material manager exists or when no material has that name.
inline bool isHeadMaterial(unsigned int material)
{
    world::MaterialManager* const materials = static_cast<world::MaterialManager*>(world::materialManager);
    if (!materials || material == 0xFFFF)
        return false;
    const unsigned int head = materials->getMaterialId(std::string("Human_head"));
    return head != 0 && head == material;
}

} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_HEADMATERIAL_H
