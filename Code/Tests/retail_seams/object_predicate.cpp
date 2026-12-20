// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Game/Objects/Game/ModuleWorldObjTemplGame.cpp"
#include "object_predicate.h"

namespace retail_seam {
bool noMobilePredicate(dice::hfe::world::IObject* object)
{ dice::hfe::world::NoMobilePredicate predicate; return predicate.predicate(object); }
unsigned int noMobileFlags()
{ dice::hfe::world::NoMobilePredicate predicate; return predicate.getFlags(); }
bool noMobilePerformCulling(dice::hfe::world::IObject* object)
{ dice::hfe::world::NoMobilePredicate predicate; return predicate.performCulling(object); }
}
