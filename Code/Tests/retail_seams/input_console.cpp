// [TEMP] [CHOSEN, not recovered] Forward to the production file-local helpers.
#include "../../BF2/IO/Module.cpp"
#include "input_console.h"
namespace retail_seam {
dice::hfe::io::IControlMap* activeControlMap() { return dice::hfe::io::getActiveControlMap(); }
dice::hfe::io::IInputDevice* inputDevice(dice::hfe::io::InputDeviceFlags device)
{ return dice::hfe::io::getInputDevice(device); }
bool inputDeviceSetInvertAxis(dice::hfe::io::InputDeviceFlags device,
                             dice::hfe::io::InputDeviceAxes axis, bool invert)
{ return dice::hfe::io::inputDevice_setInvertAxis(device, axis, invert); }
bool inputDeviceSetAxisScale(dice::hfe::io::InputDeviceFlags device,
                            dice::hfe::io::InputDeviceAxes axis, float scale)
{ return dice::hfe::io::inputDevice_setAxisScale(device, axis, scale); }
}
