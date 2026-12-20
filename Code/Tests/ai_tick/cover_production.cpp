// [TEMP] [CHOSEN, not recovered] Compile the actual cover body with an observed
// curve boundary. SCurve clamps every finite cover-distance argument to one,
// so the input width cannot be distinguished from the final urgency alone.
// The observer records the argument and forwards to the real curve unchanged.
#include "cover_observer.h"
#define cover_tick_arithmetic observed_cover_tick_arithmetic
#define SCurve ObservedSCurve
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviour/BBTakeCover.cpp"
