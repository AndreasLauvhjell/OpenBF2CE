// [TEMP] [CHOSEN, not recovered] Borrowed sound observer and smoothing replay state.
#pragma once
#include "../../BF2/Game/Objects/Game/RotationalBundle.h"
namespace retail_seam {
struct RotationSoundState {
    float value,velocity; // ELF +18C/+190
    bool playing; // +194
    dice::hfe::ISound* sound; // +1A0; restore borrowed observer before destruction
};
RotationSoundState rotationSoundState(const dice::hfe::world::RotationalBundle&);
void setRotationSoundState(dice::hfe::world::RotationalBundle&,const RotationSoundState&);
float exchangeRotationSoundSmoothTime(float); // ELF 08AAE150 indirection
}
