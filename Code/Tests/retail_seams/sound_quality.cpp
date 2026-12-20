// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Sound/BfSound.cpp"
#include "sound_quality.h"

namespace retail_seam {
const char* qualityToString(dice::hfe::SoundQuality quality) { return ::qualityToString(quality); }
}
