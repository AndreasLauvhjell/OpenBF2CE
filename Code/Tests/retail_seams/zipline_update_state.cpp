// [TEMP] [CHOSEN, not recovered] Actual rider update body and its motion fields.
#include "../../BF2/Game/Objects/Game/ZiplineContainer.h"
#include "traversal_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
using dice::hfe::Vec3;
RETAIL_MEMBER(TraversalStart,ZiplineContainer,Vec3,m_traversalStart)
RETAIL_MEMBER(TraversalEnd,ZiplineContainer,Vec3,m_traversalEnd)
RETAIL_MEMBER(TraversalAccumulated,ZiplineContainer,Vec3,m_accumulatedSlopeMotion)
}
void setZiplineTraversal(dice::hfe::world::ZiplineContainer& n,const dice::hfe::Vec3& start,const dice::hfe::Vec3& end)
{ n.*member(access::TraversalStart{})=start; n.*member(access::TraversalEnd{})=end; }
dice::hfe::Vec3& accumulatedZiplineMotion(dice::hfe::world::ZiplineContainer& n)
{ return n.*member(access::TraversalAccumulated{}); }
}
