// [TEMP] [CHOSEN, not recovered] Replay access to real rope/container methods.
#include "object_motion_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using Particles=std::vector<RopeParticle>;
using Links=std::vector<RopeLink*>;
RETAIL_MEMBER(MotionParticles,GrapplingHookRope,Particles,m_particles)
RETAIL_MEMBER(MotionLinks,GrapplingHookRope,Links,m_ropeLinks)
RETAIL_MEMBER(MotionRopeUnused,GrapplingHookRope,float,m_unusedLifetime)
RETAIL_MEMBER(MotionRopeRiders,GrapplingHookRope,int,m_riderCount)
RETAIL_MEMBER(MotionRopeOwner,GrapplingHookRope,int,m_ownerPlayerId)
RETAIL_MEMBER(MotionRopeTime,GrapplingHookRope,float,m_timeAwake)
RETAIL_MEMBER(MotionRopeAwake,GrapplingHookRope,bool,m_awake)
RETAIL_MEMBER(MotionRopeHooked,GrapplingHookRope,bool,_byte1C8)
RETAIL_MEMBER(MotionRopeHookTime,GrapplingHookRope,float,m_hookedAwakeTime)
RETAIL_MEMBER(MotionRopeHookLimit,GrapplingHookRope,float,_float1F8)
RETAIL_MEMBER(MotionRopeEventTime,GrapplingHookRope,float,m_updateEventAccumulator)
RETAIL_MEMBER(MotionRopeInterval,GrapplingHookRope,float,m_updateEventInterval)
RETAIL_MEMBER(MotionRopePending,GrapplingHookRope,bool,_byte204)
RETAIL_MEMBER(MotionRopeDt,GrapplingHookRope,float,m_deltaTime)
RETAIL_MEMBER(MotionRopeFrame,GrapplingHookRope,float,m_frameAccumulator)
RETAIL_MEMBER(MotionRopeCooldown,GrapplingHookRope,float,_float1C0)
RETAIL_MEMBER(MotionRopeLength,GrapplingHookRope,float,_float174)
RETAIL_MEMBER(MotionRopeRest,GrapplingHookRope,float,_float178)
RETAIL_MEMBER(MotionRopeCount,GrapplingHookRope,int,_dword168)
RETAIL_MEMBER(MotionUnusedLifetime,GrapplingHookRopeTemplate,float,m_ropeUnusedLifetime)
RETAIL_MEMBER(MotionAttachMovement,GrapplingHookRopeTemplate,float,m_linkAttachMovement)
RETAIL_MEMBER(MotionAttachTime,GrapplingHookRopeTemplate,float,m_linkAttachTime)
RETAIL_MEMBER(MotionClimbAngle,GrapplingHookRopeTemplate,float,m_climbableAngle)
RETAIL_MEMBER(MotionDismountAngle,GrapplingHookRopeTemplate,float,m_dismountAngle)
RETAIL_MEMBER(MotionContainerRope,GrapplingHookRopeContainer,GrapplingHookRope*,m_rope)
RETAIL_MEMBER(MotionContainerSoldier,GrapplingHookRopeContainer,Soldier*,m_soldier)
RETAIL_MEMBER(MotionContainerSegment,GrapplingHookRopeContainer,RopeLink*,m_segment)
RETAIL_MEMBER(MotionContainerIndex,GrapplingHookRopeContainer,unsigned,m_segmentIndex)
RETAIL_MEMBER(MotionContainerDt,GrapplingHookRopeContainer,float,_float3C0)
RETAIL_MEMBER(MotionContainerScale,GrapplingHookRopeContainer,float,_float3DC)
RETAIL_MEMBER(MotionContainerProgress,GrapplingHookRopeContainer,float,m_segmentProgress)
RETAIL_MEMBER(MotionContainerInput,GrapplingHookRopeContainer,float,m_eventField18)
RETAIL_MEMBER(MotionContainerRate,GrapplingHookRopeContainer,float,_float40C)
RETAIL_MEMBER(MotionContainerTime,GrapplingHookRopeContainer,float,m_animationTime)
RETAIL_MEMBER(MotionContainerState,GrapplingHookRopeContainer,GrapplingHookRopeContainer::AnimationState,m_animationState)
RETAIL_MEMBER(MotionContainerInitial,GrapplingHookRopeContainer,Vec3,m_initialSoldierPosition)
RETAIL_MEMBER(MotionContainerDetach,GrapplingHookRopeContainer,Vec3,m_detachPosition)
struct Timers { using Type=void (GrapplingHookRope::*)(float); friend Type member(Timers); };
template struct Expose<Timers,&GrapplingHookRope::handleTimers>;
struct Climbable { using Type=void (GrapplingHookRope::*)(); friend Type member(Climbable); };
template struct Expose<Climbable,&GrapplingHookRope::setClimbablePartsOfRope>;
struct LinkCollision { using Type=void (GrapplingHookRope::*)(); friend Type member(LinkCollision); };
template struct Expose<LinkCollision,&GrapplingHookRope::handleLinkCollision>;
struct Constraints { using Type=void (GrapplingHookRope::*)(); friend Type member(Constraints); };
template struct Expose<Constraints,&GrapplingHookRope::constrainParticles>;
struct Wire { using Type=bool (GrapplingHookRope::*)(const Vec3&,const float&,const float&); friend Type member(Wire); };
template struct Expose<Wire,&GrapplingHookRope::wireBoxCheckForCollision>;
struct Climber { using Type=void (GrapplingHookRopeContainer::*)(); friend Type member(Climber); };
template struct Expose<Climber,&GrapplingHookRopeContainer::handleClimber>;
struct Animation { using Type=void (GrapplingHookRopeContainer::*)(); friend Type member(Animation); };
template struct Expose<Animation,&GrapplingHookRopeContainer::updateClimbAnimation>;
struct Dismount { using Type=void (GrapplingHookRopeContainer::*)(Links::iterator,int); friend Type member(Dismount); };
template struct Expose<Dismount,&GrapplingHookRopeContainer::handleDismount>;
}
#define REF(tag) n.*member(access::tag{})
RopeMotionState ropeMotionState(GrapplingHookRope& n)
{ return {REF(MotionParticles),REF(MotionLinks),REF(MotionRopeUnused),REF(MotionRopeRiders),REF(MotionRopeOwner),
    REF(MotionRopeTime),REF(MotionRopeAwake),REF(MotionRopeHooked),REF(MotionRopeHookTime),REF(MotionRopeHookLimit),
    REF(MotionRopeEventTime),REF(MotionRopeInterval),REF(MotionRopePending),REF(MotionRopeDt),REF(MotionRopeFrame),
    REF(MotionRopeCooldown),REF(MotionRopeLength),REF(MotionRopeRest),REF(MotionRopeCount)}; }
RopeContainerMotionState ropeContainerMotionState(GrapplingHookRopeContainer& n)
{ return {REF(MotionContainerRope),REF(MotionContainerSoldier),REF(MotionContainerSegment),REF(MotionContainerIndex),
    REF(MotionContainerDt),REF(MotionContainerScale),REF(MotionContainerProgress),REF(MotionContainerInput),
    REF(MotionContainerRate),REF(MotionContainerTime),REF(MotionContainerState),REF(MotionContainerInitial),REF(MotionContainerDetach)}; }
RopeTemplateMotionState ropeTemplateMotionState(GrapplingHookRopeTemplate& n)
{ return {REF(MotionUnusedLifetime),REF(MotionAttachMovement),REF(MotionAttachTime),REF(MotionClimbAngle),REF(MotionDismountAngle)}; }
void ropeTimers(GrapplingHookRope& n,float dt) { (REF(Timers))(dt); }
void ropeClimbable(GrapplingHookRope& n) { (REF(Climbable))(); }
void ropeLinkCollision(GrapplingHookRope& n) { (REF(LinkCollision))(); }
void ropeConstraints(GrapplingHookRope& n) { (REF(Constraints))(); }
bool ropeWireBox(GrapplingHookRope& n,const Vec3& p,const float& radius,const float& up) { return (REF(Wire))(p,radius,up); }
void ropeClimber(GrapplingHookRopeContainer& n) { (REF(Climber))(); }
void ropeClimbAnimation(GrapplingHookRopeContainer& n) { (REF(Animation))(); }
void ropeDismount(GrapplingHookRopeContainer& n,unsigned index,int direction)
{ (REF(Dismount))(ropeMotionState(*ropeContainerMotionState(n).rope).links.begin()+index,direction); }
#undef REF
}
