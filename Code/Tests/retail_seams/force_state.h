// [TEMP] [CHOSEN, not recovered] Raw force-object replay inputs; no engine behavior is replaced.
#pragma once
#include "../../BF2/Game/Objects/Game/ForceObject.h"
#include "../../BF2/Game/Objects/ForceObjectTemplate.h"
namespace retail_seam {
struct ForceSettings {
    int input;
    float force;
    dice::hfe::Vec3 rotation;
    float constant, delay;
    bool counter, relative, occupied;
};
void setForceSettings(dice::hfe::world::ForceObjectTemplate&,const ForceSettings&);
float& forceInput(dice::hfe::world::ForceObject&); // ELF +0x13C
int& forceDeadline(dice::hfe::world::ForceObject&); // ELF +0x144
}
