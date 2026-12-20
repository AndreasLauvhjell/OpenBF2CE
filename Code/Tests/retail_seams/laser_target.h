// [TEMP] [CHOSEN, not recovered] Caller supplies the real component and borrowed callbacks.
#pragma once
#include "../../BF2/Game/Objects/Weapons/TargetComponents/LPTargetComp.h"
namespace retail_seam {
void updateLaserTarget(dice::hfe::world::LPTargetComp&, dice::hfe::Vec3 start, dice::hfe::Vec3 end);
unsigned int laserTargetTick(const dice::hfe::world::LPTargetComp&);
}
