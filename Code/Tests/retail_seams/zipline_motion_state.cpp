// [TEMP] [CHOSEN, not recovered] Access only; use the real object-manager virtual interface.
#include "zipline_motion_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using Riders=std::list<ISoldier*>;
RETAIL_MEMBER(LineStart,Zipline,dice::hfe::Vec3,m_startPoint)
RETAIL_MEMBER(LineEnd,Zipline,dice::hfe::Vec3,m_endPoint)
RETAIL_MEMBER(LineSoldiers,Zipline,Riders,m_soldiers)
RETAIL_MEMBER(LineId,Zipline,int,m_networkableId)
RETAIL_MEMBER(LineRiders,Zipline,int,m_riderCount)
RETAIL_MEMBER(LineReversed,Zipline,bool,_byte17C)
RETAIL_MEMBER(LineLatch,Zipline,bool,_byte18C)
RETAIL_MEMBER(LineTimeout,Zipline,float,m_timeout)
RETAIL_MEMBER(GrappleSoldiers,GrapplingHookRope,Riders,m_soldiers)
RETAIL_MEMBER(GrappleId,GrapplingHookRope,int,m_networkableId)
RETAIL_MEMBER(GrappleRiders,GrapplingHookRope,int,m_riderCount)
} using namespace access;
dice::hfe::Vec3& ziplineStart(Zipline& n) { return n.*member(LineStart{}); }
dice::hfe::Vec3& ziplineEnd(Zipline& n) { return n.*member(LineEnd{}); }
std::list<ISoldier*>& ziplineSoldiers(Zipline& n) { return n.*member(LineSoldiers{}); }
int& ziplineNetworkId(Zipline& n) { return n.*member(LineId{}); }
int& ziplineRiders(Zipline& n) { return n.*member(LineRiders{}); }
bool& ziplineReversed(Zipline& n) { return n.*member(LineReversed{}); }
bool& ziplineAttachmentLatch(Zipline& n) { return n.*member(LineLatch{}); }
float& ziplineTimeout(Zipline& n) { return n.*member(LineTimeout{}); }
std::list<ISoldier*>& grappleSoldiers(GrapplingHookRope& n) { return n.*member(GrappleSoldiers{}); }
int& grappleNetworkId(GrapplingHookRope& n) { return n.*member(GrappleId{}); }
int& grappleRiders(GrapplingHookRope& n) { return n.*member(GrappleRiders{}); }
}
