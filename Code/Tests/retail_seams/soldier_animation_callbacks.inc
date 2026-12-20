// [TEMP] [CHOSEN, not recovered] Included after the real animation TU to expose its local predicate.
#include "soldier_tick_state.h"
namespace retail_seam {
bool soldierJumpPredicate(IObject* object)
{
    dice::hfe::world::JumpTestPredicator predicate;
    return predicate.predicate(object);
}
}
