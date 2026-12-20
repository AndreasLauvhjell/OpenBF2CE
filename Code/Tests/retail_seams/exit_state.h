// [TEMP] [CHOSEN, not recovered] Real-object exit and trigger replay access.
#pragma once
#include "../../BF2/Game/Objects/Game/Parachute.h"
namespace retail_seam {
using dice::hfe::world::Parachute;
using dice::hfe::world::PlayerControlObject;
// ELF Parachute +3C0/+3C4/+3C8 and PlayerControlObject +218.
struct ParachuteTriggerState { float timer; int trigger,previous; };
ParachuteTriggerState parachuteTriggerState(const Parachute&);
void setParachuteTriggerState(Parachute&,ParachuteTriggerState);
void updateParachuteTrigger(Parachute&);
dice::anim::IAnimationSystem*& exitAnimationSystem(PlayerControlObject&);
// ELF PCO +15C weak block and +200..+20C alternate position/flag.
int*& exitOccupyingObject(PlayerControlObject&);
dice::hfe::Vec3 exitAlternatePosition(const PlayerControlObject&);
bool exitHasAlternatePosition(const PlayerControlObject&);
int exchangeExitTestLod(int);
// ELF template +20E/+20F and +1D4..+1DC.
void setExitTemplate(dice::hfe::world::PlayerControlObjectTemplate&,bool,bool,const dice::hfe::Vec3&);
}
