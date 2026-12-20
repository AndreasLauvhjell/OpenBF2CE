// [TEMP] [CHOSEN, not recovered] Observe the real formation acos argument.
#pragma once
#include "../../BF2/Platform/X87Compat.h"
namespace retail_seam { namespace ai_tick {
extern float formationAcosArgument;
extern unsigned formationAcosCalls;
}}
namespace bf2x87 { float observedFormationAcos(float); }
