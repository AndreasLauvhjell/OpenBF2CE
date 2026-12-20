// [TEMP] [CHOSEN, not recovered] Real remote-mission body and native member access.
#include "../../BF2/Game/Objects/Game/TurnableRemoteControlledObject.cpp"
#include "mission_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
using dice::hfe::Vec3;
RETAIL_MEMBER(MissionTarget,TurnableRemoteControlledObject,Vec3,m_targetDirection)
RETAIL_MEMBER(MissionForward,TurnableRemoteControlledObject,Vec3,m_initialHostForward)
RETAIL_MEMBER(MissionLast,TurnableRemoteControlledObject,Vec3,m_lastRotation)
RETAIL_MEMBER(MissionSign,TurnableRemoteControlledObject,int,m_turnDirection)
RETAIL_MEMBER(MissionProjection,TurnableRemoteControlledObject,int,m_projectionAxis)
RETAIL_MEMBER(MissionAxis,TurnableRemoteControlledObject,int,m_rotationAxis)
RETAIL_MEMBER(MissionFixed,TurnableRemoteControlledObject,int,m_fixedAxis)
RETAIL_MEMBER(MissionStatus,TurnableRemoteControlledObject,int,m_status)
RETAIL_MEMBER(MissionTargetAngle,TurnableRemoteControlledObject,float,m_targetAngle)
RETAIL_MEMBER(MissionPreviousAngle,TurnableRemoteControlledObject,float,m_previousAngle)
RETAIL_MEMBER(MissionOwner,RemoteControlledObject,IObject*,m_owner)
RETAIL_MEMBER(MissionType,RemoteControlledObjectTemplate,int,rcType)
RETAIL_MEMBER(MissionVelocity,TurnableRemoteControlledObjectTemplate,float,turnVelocity)
} }
namespace retail_seam {
using dice::hfe::world::TurnableRemoteControlledObject;
MissionState missionState(const TurnableRemoteControlledObject& n)
{ return {n.*member(access::MissionTarget{}),n.*member(access::MissionForward{}),n.*member(access::MissionLast{}),
    n.*member(access::MissionSign{}),n.*member(access::MissionProjection{}),n.*member(access::MissionAxis{}),
    n.*member(access::MissionFixed{}),n.*member(access::MissionStatus{}),n.*member(access::MissionTargetAngle{}),n.*member(access::MissionPreviousAngle{})}; }
void setMissionState(TurnableRemoteControlledObject& n,const MissionState& s)
{
    n.*member(access::MissionTarget{})=s.target; n.*member(access::MissionForward{})=s.forward;
    n.*member(access::MissionLast{})=s.lastRotation; n.*member(access::MissionSign{})=s.sign;
    n.*member(access::MissionProjection{})=s.projectionAxis; n.*member(access::MissionAxis{})=s.rotationAxis;
    n.*member(access::MissionFixed{})=s.fixedAxis; n.*member(access::MissionStatus{})=s.status;
    n.*member(access::MissionTargetAngle{})=s.targetAngle; n.*member(access::MissionPreviousAngle{})=s.previousAngle;
}
void setMissionOwner(TurnableRemoteControlledObject& n,dice::hfe::world::IObject* owner)
{ n.*member(access::MissionOwner{})=owner; }
void setMissionTemplate(dice::hfe::world::TurnableRemoteControlledObjectTemplate& t,int type,float velocity)
{ t.*member(access::MissionType{})=type; t.*member(access::MissionVelocity{})=velocity; }
}
