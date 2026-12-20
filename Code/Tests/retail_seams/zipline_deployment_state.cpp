// [TEMP] [CHOSEN, not recovered] Real zipline deployment body and state inspection.
#include "../../BF2/Game/Objects/Game/Zipline.cpp"
#include "mission_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
RETAIL_MEMBER(DeployedStart,Zipline,dice::hfe::Vec3,m_startPoint)
RETAIL_MEMBER(DeployedEnd,Zipline,dice::hfe::Vec3,m_endPoint)
RETAIL_MEMBER(DeployedRope,Zipline,ZiplineRope*,m_rope)
RETAIL_MEMBER(DeployedFlag,Zipline,bool,_byte17D)
} }
namespace retail_seam {
ZiplineDeploymentState ziplineDeploymentState(const dice::hfe::world::Zipline& n)
{ return {n.*member(access::DeployedStart{}),n.*member(access::DeployedEnd{}),n.*member(access::DeployedRope{}),n.*member(access::DeployedFlag{})}; }
}
