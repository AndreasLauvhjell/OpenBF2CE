// [TEMP] [CHOSEN, not recovered] Retail replay access only.
#pragma once
#include "../../BF2/IO/Input/Input.h"
namespace retail_seam {
dice::hfe::io::IControlMap* activeControlMap();
dice::hfe::io::IInputDevice* inputDevice(dice::hfe::io::InputDeviceFlags device);
bool inputDeviceSetInvertAxis(dice::hfe::io::InputDeviceFlags device,
                             dice::hfe::io::InputDeviceAxes axis, bool invert);
bool inputDeviceSetAxisScale(dice::hfe::io::InputDeviceFlags device,
                            dice::hfe::io::InputDeviceAxes axis, float scale);
}
