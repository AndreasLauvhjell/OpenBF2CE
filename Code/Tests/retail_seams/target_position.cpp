// [TEMP] [CHOSEN, not recovered] The arithmetic is the production helper.
#include "../../BF2/Game/Objects/Weapons/DeviationComponents/TargetDeviationComp.cpp"
#include "target_position.h"
#if DEDICATED && !defined(_MSC_VER)
namespace retail_seam {
TargetPositionOffsets targetPositionOffsets(unsigned int seed,
    const dice::hfe::world::TargetDeviationCompTemplate& objectTemplate)
{
    dice::hfe::Random random;
    random.m_seed=seed;
    const auto value=dice::hfe::world::targetPositionOffsets(random,objectTemplate);
    return {value.x,value.z,value.liveX,value.liveZ,random.m_seed};
}
}
#endif
