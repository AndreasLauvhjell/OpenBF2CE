// [TEMP] [CHOSEN, not recovered] Actual zipline state and entry bodies.
#include "../../BF2/Game/Objects/Game/Zipline.h"
#include "traversal_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
using dice::hfe::Vec3;
RETAIL_MEMBER(TraversalZipStart,Zipline,Vec3,m_startPoint)
RETAIL_MEMBER(TraversalZipEnd,Zipline,Vec3,m_endPoint)
}
void setZiplineEndpoints(dice::hfe::world::Zipline& n,const dice::hfe::Vec3& start,const dice::hfe::Vec3& end)
{ n.*member(access::TraversalZipStart{})=start; n.*member(access::TraversalZipEnd{})=end; }
}
