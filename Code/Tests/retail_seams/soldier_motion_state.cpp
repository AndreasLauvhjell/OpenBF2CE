// [TEMP] [CHOSEN, not recovered] State access without replacing production methods.
#include "soldier_motion_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using FireButtons=dice::hfe::FireButtonState[2];
RETAIL_MEMBER(InputSuppression,Soldier,float,m_inputSuppressTimer)
RETAIL_MEMBER(Facing,Soldier,float,m_facingDegrees)
RETAIL_MEMBER(PendingTurn,Soldier,float,m_float214)
RETAIL_MEMBER(LookPitch,Soldier,float,m_lookUpDownAngle)
RETAIL_MEMBER(LookYaw,Soldier,float,m_lookLeftRightAngle)
RETAIL_MEMBER(Head,Soldier,Vec3,m_headPosition)
RETAIL_MEMBER(SmoothedHeadYaw,Soldier,float,m_float230)
RETAIL_MEMBER(IkObject,Soldier,dice::hfe::world::IObject*,m_ikObject)
RETAIL_MEMBER(IkTemplate,Soldier,dice::hfe::world::IObjectTemplateComponent*,m_ikTemplateComponent)
RETAIL_MEMBER(CameraSpring,Soldier,Vec3,m_cameraSpringDisplacement)
RETAIL_MEMBER(ExplosionForce,Soldier,Vec3,m_explosionForce)
RETAIL_MEMBER(ExplosionTime,Soldier,float,m_explosionForceTime)
RETAIL_MEMBER(BodyFire,Soldier,FireButtons,m_fireButtonState)
RETAIL_MEMBER(BodySprint,Soldier,dice::hfe::SprintState,m_sprintState)
RETAIL_MEMBER(UnusedLife,PlayerControlObject,float,m_timeToLiveUnused)
RETAIL_MEMBER(UnusedReset,PlayerControlObject,float,m_timeToLiveUnusedReset)
} using namespace access;
float& soldierInputSuppression(Soldier& n) { return n.*member(InputSuppression{}); }
float& soldierFacing(Soldier& n) { return n.*member(Facing{}); }
float& soldierPendingTurn(Soldier& n) { return n.*member(PendingTurn{}); }
float& soldierLookPitch(Soldier& n) { return n.*member(LookPitch{}); }
float& soldierLookYaw(Soldier& n) { return n.*member(LookYaw{}); }
Vec3& soldierHead(Soldier& n) { return n.*member(Head{}); }
float& soldierSmoothedHeadYaw(Soldier& n) { return n.*member(SmoothedHeadYaw{}); }
dice::hfe::world::IObject*& soldierIkObject(Soldier& n) { return n.*member(IkObject{}); }
dice::hfe::world::IObjectTemplateComponent*& soldierIkTemplate(Soldier& n) { return n.*member(IkTemplate{}); }
Vec3& soldierCameraSpring(Soldier& n) { return n.*member(CameraSpring{}); }
Vec3& soldierExplosionForce(Soldier& n) { return n.*member(ExplosionForce{}); }
float& soldierExplosionTime(Soldier& n) { return n.*member(ExplosionTime{}); }
dice::hfe::FireButtonState* soldierFireButtons(Soldier& n) { return n.*member(BodyFire{}); }
dice::hfe::SprintState& soldierSprint(Soldier& n) { return n.*member(BodySprint{}); }
float& controlUnusedLife(PlayerControlObject& n) { return n.*member(UnusedLife{}); }
float& controlUnusedLifeReset(PlayerControlObject& n) { return n.*member(UnusedReset{}); }
}
