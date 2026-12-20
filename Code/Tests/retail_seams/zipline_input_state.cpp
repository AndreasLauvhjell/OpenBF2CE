// [TEMP] [CHOSEN, not recovered] Real zipline-container TU and member access.
#include "../../BF2/Game/Objects/Game/ZiplineContainer.cpp"
#include "container_input_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
RETAIL_MEMBER(LineAction,ZiplineContainer,float,m_action)
RETAIL_MEMBER(LineUse,ZiplineContainer,float,m_use)
RETAIL_MEMBER(LineThrottle,ZiplineContainer,float,m_throttle)
RETAIL_MEMBER(LineForce,ZiplineContainer,float,m_force)
RETAIL_MEMBER(LineOwner,ZiplineContainer,Zipline*,m_zipline)
RETAIL_MEMBER(LineLastPosition,ZiplineContainer,dice::hfe::Vec3,m_lastSoldierPosition)
} }
namespace retail_seam {
ZiplineInputState ziplineInputState(const dice::hfe::world::ZiplineContainer& n)
{ return {n.*member(access::LineAction{}),n.*member(access::LineUse{}),n.*member(access::LineThrottle{}),n.*member(access::LineForce{})}; }
void setZiplineInputState(dice::hfe::world::ZiplineContainer& n,ZiplineInputState s)
{ n.*member(access::LineAction{})=s.action; n.*member(access::LineUse{})=s.use; n.*member(access::LineThrottle{})=s.throttle; n.*member(access::LineForce{})=s.force; }
void setZiplineEntry(dice::hfe::world::ZiplineContainer& n,dice::hfe::world::Zipline* line)
{ n.*member(access::LineOwner{})=line; }
dice::hfe::Vec3 ziplineLastSoldierPosition(const dice::hfe::world::ZiplineContainer& n)
{ return n.*member(access::LineLastPosition{}); }
}
