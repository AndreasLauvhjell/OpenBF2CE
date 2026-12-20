// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include "../../BF2/Math/Vec3.h"
#include <vector>
namespace dice { namespace hfe { namespace world { class CollisionManager; class ResponsePhysicsManager; } } }
namespace dice { namespace hfe { namespace world { class IObject; } } }
namespace retail_seam {
bool collisionCull(bool enabled, const dice::hfe::Vec3& camera, float radiusSquared,
                   dice::hfe::world::IObject* object, float radius);
float& collisionCullMinRadius();
bool& cachedCollisionObjectsDirty(dice::hfe::world::ResponsePhysicsManager&);
const std::vector<dice::hfe::Vec3>& collisionLines(const dice::hfe::world::CollisionManager&);
}
