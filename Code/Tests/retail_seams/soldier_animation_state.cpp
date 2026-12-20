// [TEMP] [CHOSEN, not recovered] Real animation TU and its spring tuning handle.
#include "../../BF2/Game/Objects/Game/SoldierAnimation.cpp"
#include "soldier_state.h"
namespace retail_seam {
float exchangeSoldierSpringMinimum(float value)
{
    const float old=*dice::hfe::world::anim_soldier_spring_clamp;
    *dice::hfe::world::anim_soldier_spring_clamp=value; return old;
}
void soldierSpring(float stiffness,float& displacement,float dt)
{ dice::hfe::world::applySpringFunction(stiffness,displacement,dt); }
}
#include "soldier_animation_callbacks.inc"
