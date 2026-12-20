// [TEMP] [CHOSEN, not recovered] Private follow state and invocation; production math and callbacks stay real.
#include "component_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(FollowYaw, DefaultFollowComp, float, m_yawTurn)
RETAIL_MEMBER(FollowPitch, DefaultFollowComp, float, m_pitchTurn)
RETAIL_MEMBER(FollowSpeed, DefaultFollowComp, float, m_initialSpeedMagnitude)
RETAIL_MEMBER(FollowPrevious, DefaultFollowComp, Vec3, m_previousSpeed)
RETAIL_MEMBER(FollowDelay, DefaultFollowComp, unsigned int, m_delayTick)
RETAIL_MEMBER(FollowFirst, DefaultFollowComp, bool, m_firstFollow)
RETAIL_MEMBER(FollowTerminal, DefaultFollowComp, bool, m_terminal)
RETAIL_MEMBER(FollowKill, DefaultFollowComp, bool, m_killDistanceReached)
struct FollowCall {
    using Type=bool (DefaultFollowComp::*)(IObject*);
    friend Type member(FollowCall);
};
template struct Expose<FollowCall,&DefaultFollowComp::followTarget>;
} }
namespace retail_seam {
using namespace access;
void setFollowState(DefaultFollowComp& o,const FollowState& s)
{
    o.*member(FollowYaw{})=s.yaw; o.*member(FollowPitch{})=s.pitch;
    o.*member(FollowSpeed{})=s.initialSpeed; o.*member(FollowPrevious{})=s.previousSpeed;
    o.*member(FollowDelay{})=s.delay; o.*member(FollowFirst{})=s.first;
    o.*member(FollowTerminal{})=s.terminal; o.*member(FollowKill{})=s.killDistance;
}
FollowState followState(const DefaultFollowComp& o)
{
    return {o.*member(FollowYaw{}),o.*member(FollowPitch{}),o.*member(FollowSpeed{}),
            o.*member(FollowPrevious{}),o.*member(FollowDelay{}),o.*member(FollowFirst{}),
            o.*member(FollowTerminal{}),o.*member(FollowKill{})};
}
bool followTarget(DefaultFollowComp& o,IObject* target)
{ return (o.*member(FollowCall{}))(target); }
}
