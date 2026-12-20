// [TEMP] [CHOSEN, not recovered] Replay access to the production target offsets.
#pragma once
#include "../../BF2/Game/Objects/Weapons/DeviationComponents/TargetDeviationComp.h"
#include "../../BF2/Platform/X87Compat.h"
namespace retail_seam {
#if DEDICATED && !defined(_MSC_VER)
struct TargetPositionOffsets {
    float x,z;
    bf2x87::Real liveX,liveZ;
    unsigned int seed;
};
TargetPositionOffsets targetPositionOffsets(unsigned int seed,
    const dice::hfe::world::TargetDeviationCompTemplate&);
#endif
}
