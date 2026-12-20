// [TEMP] [CHOSEN, not recovered] Typed native references; ELF offsets are documented in the seam table.
#include "object_motion_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
RETAIL_MEMBER(MotionLadder,LadderContainer,Ladder*,m_ladder)
RETAIL_MEMBER(MotionAction,LadderContainer,float,m_action)
RETAIL_MEMBER(MotionThrottle,LadderContainer,float,m_throttle)
RETAIL_MEMBER(MotionForce,LadderContainer,float,m_force)
RETAIL_MEMBER(MotionSkid,LadderContainer,bool,m_skidding)
RETAIL_MEMBER(MotionUp,LadderContainer,bool,m_climbingUp)
RETAIL_MEMBER(MotionDown,LadderContainer,bool,m_climbingDown)
RETAIL_MEMBER(MotionExit,LadderContainer,LadderExitType,m_exitType)
RETAIL_MEMBER(MotionExited,LadderContainer,bool,m_justExited)
RETAIL_MEMBER(MotionVehicle,DropVehicle,IObject*,m_vehicle)
RETAIL_MEMBER(MotionChute,DropVehicle,IObject*,m_parachute)
RETAIL_MEMBER(MotionGround,DropVehicle,int,m_onGroundCount)
RETAIL_MEMBER(MotionUnused,DropVehicle,int,m_unusedVehicleCount)
RETAIL_MEMBER(MotionLanded,DropVehicle,bool,m_landed)
RETAIL_MEMBER(MotionPrevious,DropVehicle,Vec3,m_previousPosition)
RETAIL_MEMBER(MotionStationary,DropVehicle,float,m_stationaryTime)
RETAIL_MEMBER(MotionExpired,DropVehicle,bool,m_unusedVehicleExpired)
RETAIL_MEMBER(MotionAnimation,PlayerControlObject,dice::anim::IAnimationSystem*,m_activeAnimationSystem)
RETAIL_MEMBER(MotionZipline,ZiplineContainer,Zipline*,m_zipline)
RETAIL_MEMBER(MotionZipMotion,ZiplineContainer,Vec3,m_motion)
RETAIL_MEMBER(MotionZipStart,ZiplineContainer,Vec3,m_traversalStart)
RETAIL_MEMBER(MotionZipEnd,ZiplineContainer,Vec3,m_traversalEnd)
RETAIL_MEMBER(MotionZipTime,Zipline,float,m_timeout)
RETAIL_MEMBER(MotionZipRiders,Zipline,int,m_riderCount)
RETAIL_MEMBER(MotionLinkStart,RopeLink,RopeParticle*,m_startParticle)
RETAIL_MEMBER(MotionLinkEnd,RopeLink,RopeParticle*,m_endParticle)
RETAIL_MEMBER(MotionLinkDirection,RopeLink,int,m_climbDirection)
}
#define REF(tag) n.*member(access::tag{})
LadderMotionState ladderMotionState(LadderContainer& n)
{ return {REF(MotionLadder),REF(MotionAction),REF(MotionThrottle),REF(MotionForce),REF(MotionSkid),REF(MotionUp),REF(MotionDown),REF(MotionExit),REF(MotionExited)}; }
DropMotionState dropMotionState(DropVehicle& n)
{ return {REF(MotionVehicle),REF(MotionChute),REF(MotionGround),REF(MotionUnused),REF(MotionLanded),REF(MotionPrevious),REF(MotionStationary),REF(MotionExpired)}; }
dice::anim::IAnimationSystem*& motionAnimationSystem(PlayerControlObject& n) { return REF(MotionAnimation); }
ZiplineMotionState ziplineMotionState(ZiplineContainer& n)
{ return {REF(MotionZipline),REF(MotionZipMotion),REF(MotionZipStart),REF(MotionZipEnd)}; }
float& ziplineTimeout(Zipline& n) { return REF(MotionZipTime); }
int& ziplineRiderCount(Zipline& n) { return REF(MotionZipRiders); }
LinkMotionState linkMotionState(RopeLink& n)
{ return {REF(MotionLinkStart),REF(MotionLinkEnd),REF(MotionLinkDirection)}; }
#undef REF
}
