// [TEMP] [CHOSEN, not recovered] Real grappling-container TU and replay fields.
#include "../../BF2/Game/Objects/Game/GrapplingHookRopeContainer.cpp"
#include "container_input_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
RETAIL_MEMBER(GrappleUse,GrapplingHookRopeContainer,float,_float400)
RETAIL_MEMBER(GrappleAction,GrapplingHookRopeContainer,float,_float404)
RETAIL_MEMBER(GrappleThrottle,GrapplingHookRopeContainer,float,m_eventField18)
RETAIL_MEMBER(GrappleDelay,GrapplingHookRopeContainer,float,_float414)
RETAIL_MEMBER(GrappleRope,GrapplingHookRopeContainer,GrapplingHookRope*,m_rope)
RETAIL_MEMBER(GrappleSoldier,GrapplingHookRopeContainer,Soldier*,m_soldier)
RETAIL_MEMBER(GrappleSegment,GrapplingHookRopeContainer,RopeLink*,m_segment)
RETAIL_MEMBER(GrappleIndex,GrapplingHookRopeContainer,unsigned int,m_segmentIndex)
RETAIL_MEMBER(GrappleInitial,GrapplingHookRopeContainer,dice::hfe::Vec3,m_initialSoldierPosition)
RETAIL_MEMBER(GrappleDetach,GrapplingHookRopeContainer,dice::hfe::Vec3,m_detachPosition)
} }
namespace retail_seam {
GrappleInputState grappleInputState(const dice::hfe::world::GrapplingHookRopeContainer& n)
{ return {n.*member(access::GrappleUse{}),n.*member(access::GrappleAction{}),n.*member(access::GrappleThrottle{}),n.*member(access::GrappleDelay{}),n.*member(access::GrappleRope{}),n.*member(access::GrappleSoldier{}),n.*member(access::GrappleSegment{}),n.*member(access::GrappleIndex{}),n.*member(access::GrappleInitial{}),n.*member(access::GrappleDetach{})}; }
void setGrappleInputState(dice::hfe::world::GrapplingHookRopeContainer& n,const GrappleInputState& s)
{
    n.*member(access::GrappleUse{})=s.use; n.*member(access::GrappleAction{})=s.action;
    n.*member(access::GrappleThrottle{})=s.throttle; n.*member(access::GrappleDelay{})=s.delay;
    n.*member(access::GrappleRope{})=s.rope; n.*member(access::GrappleSoldier{})=s.soldier;
    n.*member(access::GrappleSegment{})=s.segment; n.*member(access::GrappleIndex{})=s.index;
    n.*member(access::GrappleInitial{})=s.initial; n.*member(access::GrappleDetach{})=s.detach;
}
}
