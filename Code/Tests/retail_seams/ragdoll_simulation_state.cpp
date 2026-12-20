// [TEMP] [CHOSEN, not recovered] Real ragdoll TU exposes interpolation and debug callbacks.
#include "../../BF2/Animation/BoneAnimation/RagDoll.cpp"
#include "object_motion_state.h"
namespace retail_seam {
float exchangeRagDollInterpolation(float value)
{ const float old=*dice::anim::rd_netInterpolate; *dice::anim::rd_netInterpolate=value; return old; }
void ragDollDebugSegment(const Vec3& a,const Vec3& b,dice::hfe::geom::IDebugRenderer* renderer)
{ dice::hfe::Vec4 red{1,0,0,1}; dice::anim::queueSegment(renderer,a,b,red,true); }
}
