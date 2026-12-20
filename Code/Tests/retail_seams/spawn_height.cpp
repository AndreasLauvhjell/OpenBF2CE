// [TEMP] [CHOSEN, not recovered] No substituted component behavior.
#include "spawn_height.h"
#include "member_access.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
namespace dice { namespace hfe { namespace world { extern IBase* heightmapCluster; } } }
namespace retail_seam { namespace access {
struct SpawnHeightCall {
    using Type = bool (dice::hfe::world::SpawnObjectFireComp::*)();
    friend Type member(SpawnHeightCall);
};
template struct Expose<SpawnHeightCall,&dice::hfe::world::SpawnObjectFireComp::checkHeight>;
} }
namespace retail_seam {
bool checkSpawnHeight(dice::hfe::world::SpawnObjectFireComp& component,
    dice::hfe::world::IHeightmapCluster& cluster, dice::hfe::world::ObjectManager& manager)
{
    using namespace dice::hfe::world;
    using namespace access;
    struct Restore {
        dice::hfe::IBase* cluster;
        ObjectManager* manager;
        ~Restore() { heightmapCluster=cluster; objectManager=manager; }
    } restore{heightmapCluster,objectManager};
    heightmapCluster=&cluster;
    objectManager=&manager;
    return (component.*member(SpawnHeightCall{}))();
}
}
