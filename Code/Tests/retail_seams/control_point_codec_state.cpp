// [TEMP] [CHOSEN, not recovered] Access to the real control-point baseline ring.
#include "network_motion_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using Ring=dice::hfe::ControlPointNetworkable::BaseLine*;
RETAIL_MEMBER(ControlPointRing,dice::hfe::ControlPointNetworkable,Ring,m_baselines)
} using namespace access;
dice::hfe::ControlPointNetworkable::BaseLine* controlPointBaselines(dice::hfe::ControlPointNetworkable& n)
{ return n.*member(ControlPointRing{}); }
}
