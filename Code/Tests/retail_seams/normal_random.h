// [TEMP] [CHOSEN, not recovered] Shared normal-cache access for retail replay.
#pragma once
#include "../../BF2/Core/Random.h"
namespace retail_seam {
// ELF 0x08987784 and 0x08AACDEC. Preserve the cached float even when invalid.
void setNormalRandomCache(bool valid, float value);
void normalRandomCache(bool& valid, float& value);
}
