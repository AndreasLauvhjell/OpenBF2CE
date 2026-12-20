// [TEMP] [CHOSEN, not recovered] Forward to the production file-local helpers.
#include "../../BF2/Animation/BoneAnimation/ModuleBoneAnimation.cpp"
#include "bone_animation.h"
namespace retail_seam {
dice::anim::AnimationManager* activeAnimationManager()
{ return dice::hfe::animationTools::getActiveAnimationManager(); }
dice::anim::BoneAnimation* activeAnimation()
{ return dice::hfe::animationTools::getActiveAnimation(); }
}
