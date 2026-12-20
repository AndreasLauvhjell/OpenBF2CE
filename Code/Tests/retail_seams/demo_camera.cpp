// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Game/DemoRecorder/DemoSpectatorCamera.cpp"
#include "demo_camera.h"

namespace retail_seam {
float lerpFloat(float a, float b, float t) { return ::lerp<float>(a, b, t); }
dice::hfe::Vec3 lerpVec3(dice::hfe::Vec3 a, dice::hfe::Vec3 b, float t)
{ return ::lerp<dice::hfe::Vec3>(a, b, t); }
}
