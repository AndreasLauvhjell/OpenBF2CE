// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Physics/ResponsePhysicsManager.cpp"
#include "collision_culler.h"
#include "soldier_resolution_state.h"
#include "../../BF2/Physics/CollisionManager.h"
#include "member_access.h"

namespace retail_seam { namespace access {
RETAIL_MEMBER(CollisionCacheDirty,dice::hfe::world::ResponsePhysicsManager,bool,m_cachedCollisionObjectsDirty)
using CollisionLines=std::vector<dice::hfe::Vec3>;
RETAIL_MEMBER(CollisionLineVertices,dice::hfe::world::CollisionManager,CollisionLines,m_lineVertices)
} }

namespace retail_seam {
bool collisionCull(bool enabled, const dice::hfe::Vec3& camera, float radiusSquared,
                   dice::hfe::world::IObject* object, float radius)
{
    CollisionTestCuller culler = {enabled, camera, radiusSquared};
    return culler.cull(object, radius);
}
float& collisionCullMinRadius() { return dice::hfe::world::s_cullMinRadius; }
bool& cachedCollisionObjectsDirty(dice::hfe::world::ResponsePhysicsManager& manager)
{ return manager.*member(access::CollisionCacheDirty{}); }
const std::vector<dice::hfe::Vec3>& collisionLines(const dice::hfe::world::CollisionManager& manager)
{ return manager.*member(access::CollisionLineVertices{}); }
std::vector<dice::hfe::world::IObject*>& soldierResolutionCandidates()
{ return dice::hfe::world::s_soldierCandidates; }
std::vector<dice::hfe::world::IObject*>& soldierResolutionObjects()
{ return dice::hfe::world::s_collisionObjects; }
int exchangeSoldierBoxPrefilter(int value)
{
    const int previous=dice::hfe::world::s_useBoxPrefilter;
    dice::hfe::world::s_useBoxPrefilter=value;
    return previous;
}
}
