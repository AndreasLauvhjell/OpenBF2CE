// [TEMP] [CHOSEN, not recovered] Additional state for recorded movement and pose replay.
#pragma once
#include "soldier_state.h"
#include "../../BF2/Game/Objects/Game/PlayerControlObject.h"
namespace retail_seam {
float& soldierInputSuppression(Soldier&); // ELF +394
float& soldierFacing(Soldier&); // +1F0
float& soldierPendingTurn(Soldier&); // +214
float& soldierLookPitch(Soldier&); // +204
float& soldierLookYaw(Soldier&); // +20C
Vec3& soldierHead(Soldier&); // +234
float& soldierSmoothedHeadYaw(Soldier&); // +230
dice::hfe::world::IObject*& soldierIkObject(Soldier&); // +264; borrowed
dice::hfe::world::IObjectTemplateComponent*& soldierIkTemplate(Soldier&); // +268; borrowed
Vec3& soldierCameraSpring(Soldier&); // +288
Vec3& soldierExplosionForce(Soldier&); // +244
float& soldierExplosionTime(Soldier&); // +250
dice::hfe::FireButtonState* soldierFireButtons(Soldier&); // +2F4; two owned states
dice::hfe::SprintState& soldierSprint(Soldier&); // +2FC
float& controlUnusedLife(PlayerControlObject&); // +1EC
float& controlUnusedLifeReset(PlayerControlObject&); // +1F0
}
