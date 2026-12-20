// [TEMP] [CHOSEN, not recovered] Raw state access for recorded soldier replays.
#pragma once
#include "../../BF2/Physics/SoldierPhysicsNode.h"
#include "../../BF2/Physics/SoldierResponse.h"
#include "../../BF2/Game/Objects/Game/Soldier.h"
#include "../../BF2/Game/Objects/Game/RotationalBundle.h"
#include "../../BF2/Game/Objects/Game/Parachute.h"
namespace retail_seam {
using dice::hfe::Vec3;
using namespace dice::hfe::world;
struct SoldierContactState {
    Vec3 positionAdjust,speedAdjust,surfaceSpeed,averageSpeed,normal; // +94/+A0/+AC/+B8/+C4
    int count; // +D0
    float friction,elasticity,resistance; // +D4/+D8/+DC
    unsigned char flags,grip; // +E0/+E1
    bool previousGround,ground,floating; // +F9/+FA/+FB
};
SoldierContactState soldierContactState(const SoldierResponsePhysics&);
void setSoldierContactState(SoldierResponsePhysics&,const SoldierContactState&);
struct SoldierContactTuning { float pivot,crouch,prone; }; // 08ABAE40/38/3C
SoldierContactTuning exchangeSoldierContactTuning(const SoldierContactTuning&);
// initLatencyCompensation owns the 16 entries. Never replace or transfer their allocation.
SoldierPhysicsNode::LatencyEntry* soldierLatency(SoldierPhysicsNode&); // +104
int& soldierLatencyIndex(SoldierPhysicsNode&); // +108
Vec3& soldierAngularSpeed(SoldierPhysicsNode&); // +94
Vec3& soldierFriction(SoldierPhysicsNode&); // +A0
int& soldierContactCount(SoldierPhysicsNode&); // +AC
struct SoldierMovementState {
    float strafe,forward; // +1F4/+1F8
    int pose,requestedPose,latch; // +1FC/+200/+218
    float cameraPitch,cameraYaw; // +208/+210
    int landedTick; // +224 (unsigned bits)
    float jumpAge,jumpSpeed; // +274/+278
    bool swimming,skydiving; // +2A0/+2BC
    int speedIndex; // +2A4
    float progress,duration,outgoingSpeed; // +2A8/+2AC/+2B0
    float fireDelay,timers[5],proneFireDelay; // +39C/+3A0..3B0/+3B4
};
SoldierMovementState soldierMovementState(const Soldier&);
void setSoldierMovementState(Soldier&,const SoldierMovementState&);
std::vector<IObject*>& soldierAllWeapons(Soldier&); // +160; calcAmmoStatus's flat list
dice::anim::RagDoll*& soldierRagdoll(Soldier&); // +220; restore borrowed fixture pointers before destruction
dice::anim::Skeleton*& soldierCollisionSkeleton(Soldier&); // +25C; same ownership rule
int& soldierCharacterMode(Soldier&); // +284; temporary collision-pose evaluation
int& soldierAnimationTick(Soldier&); // +26C
int& soldierAnimationPose(Soldier&); // +270
struct SoldierMovementTuning {
    float press,release,velocity,jump,lookX,lookY,clearance,radius,height,speeds[7];
};
SoldierMovementTuning exchangeSoldierMovementTuning(const SoldierMovementTuning&);
// Restoring animation spring minimum: 08AADA34. Call the production free function.
float exchangeSoldierSpringMinimum(float);
void soldierSpring(float,float&,float);
struct RotationLimitState {
    Vec3 rotation,speed,input,excess,forward,restore,regulate; // +140/+14C/+158/+164/+170/+17C/+1A4
    bool initial,settled,autoRotating,continuous; // +188/+189/+195/+196
    float countdown; // +198
    IPlayer* inputOwner; // +19C
};
RotationLimitState rotationLimitState(const RotationalBundle&);
void setRotationLimitState(RotationalBundle&,const RotationLimitState&);
float& parachuteDisableTimer(Parachute&); // +3C0
int& parachuteTrigger(Parachute&); // +3C4
}
