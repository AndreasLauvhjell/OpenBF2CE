// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
namespace dice { namespace hfe { namespace world { class IObject; } } }
namespace retail_seam {
void ufChildren(dice::hfe::world::IObject* object, unsigned int set, unsigned int clear);
void ufRecurse(dice::hfe::world::IObject* object, unsigned int set, unsigned int clear);
}
