// [TEMP] [CHOSEN, not recovered] Ragdoll fields are public in the production declarations.
#pragma once
#include "../../BF2/Animation/BoneAnimation/RagDoll.h"
#include "../../BF2/Animation/BoneAnimation/RagDollTemplate.h"
namespace retail_seam {
struct RagDollCollisionSettings { int object,capsule,land; };
RagDollCollisionSettings exchangeRagDollCollisionSettings(RagDollCollisionSettings);
dice::hfe::Vec3 ragDollLowestPosition(dice::anim::RagDoll&);
}
