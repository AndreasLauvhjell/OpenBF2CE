// [TEMP] [CHOSEN, not recovered] Observation forwards to the production library.
#include "formation_observer.h"
namespace retail_seam { namespace ai_tick {
float formationAcosArgument;
unsigned formationAcosCalls;
}}
namespace bf2x87 {
float observedFormationAcos(float value)
{
    retail_seam::ai_tick::formationAcosArgument=value;
    ++retail_seam::ai_tick::formationAcosCalls;
    return libAcosfStored(value);
}
}
