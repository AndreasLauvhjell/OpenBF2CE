// [TEMP] [CHOSEN, not recovered] Raw vehicle attachment state for instruction replay.
#pragma once
#include "../../BF2/Game/Objects/Game/LandingGear.h"
#include "../../BF2/Game/Objects/Game/Wing.h"
#include "../../BF2/Game/Objects/Game/FloatingBundle.h"
#include "../../BF2/Game/Objects/Game/Rotor.h"
#include "../../BF2/Physics/PhysicsFloatingBundle.h"
#include "../../BF2/Game/Objects/Game/RopeLink.h"
namespace retail_seam {
struct LandingGearState { float upDelay,downDelay; bool up; unsigned tick; };
LandingGearState landingGearState(const dice::hfe::world::LandingGear&);
void setLandingGearState(dice::hfe::world::LandingGear&,const LandingGearState&);
float& wingRegulator(dice::hfe::world::Wing&);
float& floaterAngle(dice::hfe::world::FloatingBundle&);
struct FloatingState { float angle,offset,step; };
FloatingState floatingState(const dice::hfe::world::PhysicsFloatingBundle&);
void setFloatingState(dice::hfe::world::PhysicsFloatingBundle&,const FloatingState&);
struct RotorState { int geometry; float timer,speed; dice::hfe::Vec3 rotation; };
RotorState rotorState(const dice::hfe::world::Rotor&);
void setRotorState(dice::hfe::world::Rotor&,const RotorState&);
void setRopeLinkParticles(dice::hfe::world::RopeLink&,
    dice::hfe::world::RopeParticle*,dice::hfe::world::RopeParticle*);
}
