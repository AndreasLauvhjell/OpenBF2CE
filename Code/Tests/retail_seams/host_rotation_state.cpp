// [TEMP] [CHOSEN, not recovered] Actual host-transform body and previous rotation.
#include "../../BF2/Game/Objects/Game/TurnableRemoteControlledObject.h"
#include "traversal_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
RETAIL_MEMBER(RemoteHost,RemoteControlledObject,IObject*,m_owner)
RETAIL_MEMBER(RemoteRotation,TurnableRemoteControlledObject,dice::hfe::Vec3,m_lastRotation)
}
void setRemoteHost(dice::hfe::world::TurnableRemoteControlledObject& n,dice::hfe::world::IObject* host,const dice::hfe::Vec3& last)
{ n.*member(access::RemoteHost{})=host; n.*member(access::RemoteRotation{})=last; }
dice::hfe::Vec3 remoteLastRotation(const dice::hfe::world::TurnableRemoteControlledObject& n)
{ return n.*member(access::RemoteRotation{}); }
}
