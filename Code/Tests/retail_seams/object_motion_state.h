// [TEMP] [CHOSEN, not recovered] Replay access to actual object-motion bodies and fields.
#pragma once
#include "../../BF2/Game/Objects/Game/LadderContainer.h"
#include "../../BF2/Game/Objects/Game/DropVehicle.h"
#include "../../BF2/Game/Objects/Game/GrapplingHookRope.h"
#include "../../BF2/Game/Objects/GrapplingHookRopeTemplate.h"
#include "../../BF2/Game/Objects/Game/GrapplingHookRopeContainer.h"
#include "../../BF2/Game/Objects/Game/RopeLink.h"
#include "../../BF2/Game/Objects/Game/Zipline.h"
#include "../../BF2/Game/Objects/Game/ZiplineContainer.h"
#include "../../BF2/Animation/BoneAnimation/RagDollTemplate.h"
#include "../../BF2/GeomMisc/DebugRenderer.h"
namespace retail_seam {
using dice::hfe::Vec3;
using namespace dice::hfe::world;
struct LadderMotionState {
    Ladder*& ladder; float& action; float& throttle; float& force;
    bool& skid; bool& up; bool& down;
    LadderExitType& exit; bool& justExited;
};
LadderMotionState ladderMotionState(LadderContainer&);
struct DropMotionState {
    IObject*& vehicle; IObject*& chute; int& groundCount; int& unusedCount;
    bool& landed; Vec3& previous; float& stationary;
    bool& unusedExpired;
};
DropMotionState dropMotionState(DropVehicle&);
dice::anim::IAnimationSystem*& motionAnimationSystem(PlayerControlObject&);
struct ZiplineMotionState { Zipline*& line; Vec3& motion; Vec3& start; Vec3& end; };
ZiplineMotionState ziplineMotionState(ZiplineContainer&);
float& ziplineTimeout(Zipline&);
int& ziplineRiderCount(Zipline&);
struct LinkMotionState { RopeParticle*& start; RopeParticle*& end; int& direction; };
LinkMotionState linkMotionState(RopeLink&);
struct RopeMotionState {
    std::vector<RopeParticle>& particles; std::vector<RopeLink*>& links;
    float& unused; int& riders; int& owner; float& timeAwake; bool& awake;
    bool& hooked; float& hookedTime; float& hookedLimit; float& eventTime;
    float& eventInterval; bool& pending; float& dt; float& frameTime;
    float& cooldown; float& length; float& restSquared; int& linkCount;
};
RopeMotionState ropeMotionState(GrapplingHookRope&);
struct RopeTemplateMotionState {
    float& unusedLifetime; float& attachMovement; float& attachTime;
    float& climbAngle; float& dismountAngle;
};
RopeTemplateMotionState ropeTemplateMotionState(GrapplingHookRopeTemplate&);
void ropeTimers(GrapplingHookRope&,float);
void ropeClimbable(GrapplingHookRope&);
void ropeLinkCollision(GrapplingHookRope&);
void ropeConstraints(GrapplingHookRope&);
bool ropeWireBox(GrapplingHookRope&,const Vec3&,const float&,const float&);
struct RopeContainerMotionState {
    GrapplingHookRope*& rope; Soldier*& soldier; RopeLink*& segment; unsigned& index;
    float& dt; float& scale; float& progress; float& input; float& rate;
    float& animationTime; GrapplingHookRopeContainer::AnimationState& state;
    Vec3& initial; Vec3& detach;
};
RopeContainerMotionState ropeContainerMotionState(GrapplingHookRopeContainer&);
void ropeClimber(GrapplingHookRopeContainer&);
void ropeClimbAnimation(GrapplingHookRopeContainer&);
void ropeDismount(GrapplingHookRopeContainer&,unsigned link,int direction);
float exchangeRagDollInterpolation(float);
void ragDollDebugSegment(const Vec3&,const Vec3&,dice::hfe::geom::IDebugRenderer*);
}
