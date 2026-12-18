// [CHOSEN, not recovered] Native carrier for engine values returned in retail ST0.
#ifndef BF2_GAME_OBJECTS_ENGINEVALUE_H
#define BF2_GAME_OBJECTS_ENGINEVALUE_H
#include "../../Platform/X87Compat.h"
namespace bf2x87 {
// Dedicated callers can consume an unspilled ST0 result. Client getters return
// binary32 directly; no engine getter crosses the AI library boundary.
#if DEDICATED
using EngineValue = Real;
#else
using EngineValue = float;
#endif
// Load the image-local return into the caller's arithmetic policy.
static inline Real engineRegister(EngineValue value) { return Real(value); }
}
#endif
