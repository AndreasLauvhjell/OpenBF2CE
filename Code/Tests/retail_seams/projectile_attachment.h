// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
namespace dice { namespace hfe { namespace world { class IPhysicsNode; class GenericProjectile; } } }
namespace retail_seam { bool getIsAttached(dice::hfe::world::IPhysicsNode* node, dice::hfe::world::GenericProjectile* projectile); }
