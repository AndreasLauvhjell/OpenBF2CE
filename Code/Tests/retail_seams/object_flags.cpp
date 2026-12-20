// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Scene/Object/Object.cpp"
#include "object_flags.h"

namespace retail_seam {
void ufChildren(dice::hfe::world::IObject* object, unsigned int set, unsigned int clear)
{ dice::hfe::world::uf_childrenHelper(object, set, clear); }
void ufRecurse(dice::hfe::world::IObject* object, unsigned int set, unsigned int clear)
{ dice::hfe::world::uf_recurseHelper(object, set, clear); }
}
