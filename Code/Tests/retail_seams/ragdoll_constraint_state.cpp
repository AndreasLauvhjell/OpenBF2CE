// [TEMP] [CHOSEN, not recovered] Real ragdoll TU for constraint replay.
#include "../../BF2/Animation/BoneAnimation/RagDoll.cpp"
#include "ragdoll_constraint_state.h"
namespace retail_seam {
RagDollCollisionSettings exchangeRagDollCollisionSettings(RagDollCollisionSettings s)
{
    using namespace dice::anim;
    const RagDollCollisionSettings old{*rd_useObjectCollision,*rd_useCapsuleCollision,*rd_useLandCollision};
    *rd_useObjectCollision=s.object; *rd_useCapsuleCollision=s.capsule; *rd_useLandCollision=s.land;
    return old;
}
dice::hfe::Vec3 ragDollLowestPosition(dice::anim::RagDoll& n) { return n.getLowestVisiblePosition(); }
}
