// [TEMP] [CHOSEN, not recovered] Invoke the real height check with borrowed collaborators.
#pragma once
#include "../../BF2/Game/Objects/Weapons/FireComponents/SpawnObjectFireComp.h"
#include "../../BF2/Physics/HeightmapCluster.h"
namespace dice { namespace hfe { namespace world { class ObjectManager; } } }
namespace retail_seam {
// The initialized owner must supply getPlayerByForce; the player supplies both
// default-vehicle answers. Callbacks record terrain/water/ray inputs and write
// the ray's IObject* output. Restores both globals before returning.
bool checkSpawnHeight(dice::hfe::world::SpawnObjectFireComp&,
    dice::hfe::world::IHeightmapCluster&, dice::hfe::world::ObjectManager&);
}
