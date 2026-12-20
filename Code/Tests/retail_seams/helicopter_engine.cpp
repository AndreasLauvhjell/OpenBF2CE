// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Game/Objects/Game/PlayerControlObjectUtils.cpp"
#include "helicopter_engine.h"

namespace retail_seam {
dice::hfe::world::IObject* findHelicopterMainEngineObject(dice::hfe::world::IObject* object)
{ return dice::hfe::world::findHelicopterMainEngineObject(object); }
}
