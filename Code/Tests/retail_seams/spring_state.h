// [TEMP] [CHOSEN, not recovered] Raw suspension replay state; public methods stay production calls.
#pragma once
#include "../../BF2/Physics/PhysicsSpring.h"
namespace retail_seam {
struct SpringState { dice::hfe::Vec3 relation,deflection; float auxiliary,spin,angle; };
SpringState springState(const dice::hfe::world::PhysicsSpring&);
void setSpringState(dice::hfe::world::PhysicsSpring&,const SpringState&);
struct SpringTuning { int forceSleeping,forceAwake; };
SpringTuning exchangeSpringTuning(const SpringTuning&);
}
