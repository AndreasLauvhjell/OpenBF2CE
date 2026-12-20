// [TEMP] [CHOSEN, not recovered] Access to the constructor's process-wide table.
#pragma once
#include "../../BF2/Game/Objects/Weapons/DeviationComponents/DeviationComp.h"
namespace retail_seam {
// Reset before construction to exercise the first-instance arm. That arm always
// seeds +0x24 to 135150 (ELF 0x0825C2F3); subsequent constructors retain the default.
void setDeviationTableInitialized(bool initialized);
const float* deviationNormalTable(); // 1024 float stores, ELF 0x0825C306..0x0825C31A
void setDeviationSample(unsigned int index, float value);
void setDeviationFields(dice::hfe::world::DeviationComp*, const float (&values)[4]);
dice::hfe::world::DeviationComp* makeDeviation(dice::hfe::world::DeviationCompTemplate* objectTemplate);
void destroyDeviation(dice::hfe::world::DeviationComp* object);
unsigned int deviationRandomState(const dice::hfe::world::DeviationComp* object);
// Constructor fields at ELF +0x14, +0x18, +0x1C, +0x20, and +0x28.
void deviationFields(const dice::hfe::world::DeviationComp* object, float (&values)[4],
                     dice::hfe::world::DeviationCompTemplate*& objectTemplate);
}
