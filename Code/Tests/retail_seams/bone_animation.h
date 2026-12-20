// [TEMP] [CHOSEN, not recovered] Retail replay access only.
#pragma once
namespace dice { namespace anim { class AnimationManager; class BoneAnimation; } }
namespace retail_seam {
dice::anim::AnimationManager* activeAnimationManager();
dice::anim::BoneAnimation* activeAnimation();
}
