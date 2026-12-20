// [TEMP] [CHOSEN, not recovered] Access only; axis state uses rotation_limits_state.
#include "rotation_axis_state.h"
#include "../../BF2/Game/Utility/Vars.h"
namespace retail_seam {
RotationAxisTuning exchangeRotationAxisTuning(const RotationAxisTuning& value)
{
    int* const model=dice::hfe::Vars::getInt("rot-use-old",1);
    float* const cap=dice::hfe::Vars::getFloat("rotationalbundle-max-speed-mod",30);
    const RotationAxisTuning previous{*model,*cap};
    *model=value.oldModel; *cap=value.capModifier;
    return previous;
}
}
