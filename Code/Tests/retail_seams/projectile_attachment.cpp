// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Game/Objects/Networkables/GenericProjectileNetworkable.cpp"
#include "projectile_attachment.h"

namespace retail_seam {
bool getIsAttached(dice::hfe::world::IPhysicsNode* node, dice::hfe::world::GenericProjectile* projectile)
{ return dice::hfe::getIsAttached(node, projectile); }
}
