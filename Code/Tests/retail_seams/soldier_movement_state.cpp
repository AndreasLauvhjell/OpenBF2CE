// [TEMP] [CHOSEN, not recovered] Real soldier movement and its tuning handles.
#include "../../BF2/Game/Objects/Game/Soldier.cpp"
#include "soldier_state.h"
#include "member_access.h"
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(SoldierMovementStrafe,Soldier,float,m_smoothedStrafe)
RETAIL_MEMBER(SoldierMovementForward,Soldier,float,m_smoothedForward)
RETAIL_MEMBER(SoldierMovementPose,Soldier,int,m_pose)
RETAIL_MEMBER(SoldierMovementRequested,Soldier,int,m_requestedPose)
RETAIL_MEMBER(SoldierMovementLatch,Soldier,int,m_poseInputLatch)
RETAIL_MEMBER(SoldierMovementPitch,Soldier,float,m_cameraPitch)
RETAIL_MEMBER(SoldierMovementYaw,Soldier,float,m_cameraYaw)
RETAIL_MEMBER(SoldierMovementLanded,Soldier,int,m_dword224)
RETAIL_MEMBER(SoldierMovementAge,Soldier,float,m_float274)
RETAIL_MEMBER(SoldierMovementJump,Soldier,float,m_float278)
RETAIL_MEMBER(SoldierMovementSwimming,Soldier,bool,m_isSwimming)
RETAIL_MEMBER(SoldierMovementDiving,Soldier,bool,m_isSkyDiving)
RETAIL_MEMBER(SoldierMovementIndex,Soldier,int,m_soldierSpeedIndex)
RETAIL_MEMBER(SoldierMovementProgress,Soldier,float,m_poseChangeProgress)
RETAIL_MEMBER(SoldierMovementDuration,Soldier,float,m_poseChangeDuration)
RETAIL_MEMBER(SoldierMovementOutgoing,Soldier,float,m_soldierSpeed)
RETAIL_MEMBER(SoldierMovementFire,Soldier,float,m_fireDelayAfterJump)
RETAIL_MEMBER(SoldierMovementProneFire,Soldier,float,m_float3B4)
using SoldierTimers=float[5];
RETAIL_MEMBER(SoldierMovementTimers,Soldier,SoldierTimers,m_poseTimers)
using SoldierWeapons=std::vector<IObject*>;
RETAIL_MEMBER(SoldierMovementWeapons,Soldier,SoldierWeapons,m_weaponVec)
RETAIL_MEMBER(SoldierMovementRagdoll,Soldier,dice::anim::RagDoll*,m_ragDoll)
RETAIL_MEMBER(SoldierMovementSkeleton,Soldier,dice::anim::Skeleton*,m_collisionSkeleton)
RETAIL_MEMBER(SoldierMovementMode,Soldier,int,m_characterMode)
RETAIL_MEMBER(SoldierMovementTick,Soldier,int,m_dword26C)
RETAIL_MEMBER(SoldierMovementPoseCache,Soldier,int,m_dword270)
} }
namespace retail_seam {
using namespace access;
std::vector<IObject*>& soldierAllWeapons(Soldier& n) { return n.*member(SoldierMovementWeapons{}); }
dice::anim::RagDoll*& soldierRagdoll(Soldier& n) { return n.*member(SoldierMovementRagdoll{}); }
dice::anim::Skeleton*& soldierCollisionSkeleton(Soldier& n) { return n.*member(SoldierMovementSkeleton{}); }
int& soldierCharacterMode(Soldier& n) { return n.*member(SoldierMovementMode{}); }
int& soldierAnimationTick(Soldier& n) { return n.*member(SoldierMovementTick{}); }
int& soldierAnimationPose(Soldier& n) { return n.*member(SoldierMovementPoseCache{}); }
SoldierMovementState soldierMovementState(const Soldier& n)
{
    SoldierMovementState s{};
    s.strafe=n.*member(SoldierMovementStrafe{});
    s.forward=n.*member(SoldierMovementForward{});
    s.pose=n.*member(SoldierMovementPose{});
    s.requestedPose=n.*member(SoldierMovementRequested{});
    s.latch=n.*member(SoldierMovementLatch{});
    s.cameraPitch=n.*member(SoldierMovementPitch{});
    s.cameraYaw=n.*member(SoldierMovementYaw{});
    s.landedTick=n.*member(SoldierMovementLanded{});
    s.jumpAge=n.*member(SoldierMovementAge{});
    s.jumpSpeed=n.*member(SoldierMovementJump{});
    s.swimming=n.*member(SoldierMovementSwimming{});
    s.skydiving=n.*member(SoldierMovementDiving{});
    s.speedIndex=n.*member(SoldierMovementIndex{});
    s.progress=n.*member(SoldierMovementProgress{});
    s.duration=n.*member(SoldierMovementDuration{});
    s.outgoingSpeed=n.*member(SoldierMovementOutgoing{});
    s.fireDelay=n.*member(SoldierMovementFire{});
    s.proneFireDelay=n.*member(SoldierMovementProneFire{});
    for (int i=0;i<5;++i) s.timers[i]=(n.*member(SoldierMovementTimers{}))[i];
    return s;
}
void setSoldierMovementState(Soldier& n,const SoldierMovementState& s)
{
    n.*member(SoldierMovementStrafe{})=s.strafe;
    n.*member(SoldierMovementForward{})=s.forward;
    n.*member(SoldierMovementPose{})=s.pose;
    n.*member(SoldierMovementRequested{})=s.requestedPose;
    n.*member(SoldierMovementLatch{})=s.latch;
    n.*member(SoldierMovementPitch{})=s.cameraPitch;
    n.*member(SoldierMovementYaw{})=s.cameraYaw;
    n.*member(SoldierMovementLanded{})=s.landedTick;
    n.*member(SoldierMovementAge{})=s.jumpAge;
    n.*member(SoldierMovementJump{})=s.jumpSpeed;
    n.*member(SoldierMovementSwimming{})=s.swimming;
    n.*member(SoldierMovementDiving{})=s.skydiving;
    n.*member(SoldierMovementIndex{})=s.speedIndex;
    n.*member(SoldierMovementProgress{})=s.progress;
    n.*member(SoldierMovementDuration{})=s.duration;
    n.*member(SoldierMovementOutgoing{})=s.outgoingSpeed;
    n.*member(SoldierMovementFire{})=s.fireDelay;
    n.*member(SoldierMovementProneFire{})=s.proneFireDelay;
    for (int i=0;i<5;++i) (n.*member(SoldierMovementTimers{}))[i]=s.timers[i];
}
SoldierMovementTuning exchangeSoldierMovementTuning(const SoldierMovementTuning& s)
{
    SoldierMovementTuning old{*g_inputPressRateVar,*g_inputReleaseRateVar,*g_speedToVelocityVar,
        *g_jumpSpeedFactorVar,*g_lookFactorXVar,*g_lookFactorYVar,*g_proneWaterClearanceVar,
        *g_soldierRadiusVar,*g_soldierStandingHeightVar,{}};
    for (int i=0;i<7;++i) { old.speeds[i]=g_soldierSpeedsStorage[i]; g_soldierSpeedsStorage[i]=s.speeds[i]; }
    *g_inputPressRateVar=s.press; *g_inputReleaseRateVar=s.release; *g_speedToVelocityVar=s.velocity;
    *g_jumpSpeedFactorVar=s.jump; *g_lookFactorXVar=s.lookX; *g_lookFactorYVar=s.lookY;
    *g_proneWaterClearanceVar=s.clearance; *g_soldierRadiusVar=s.radius; *g_soldierStandingHeightVar=s.height;
    return old;
}
}

