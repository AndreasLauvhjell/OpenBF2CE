// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
namespace dice { namespace hfe { namespace world { class IObject; } } }
namespace retail_seam {
bool noMobilePredicate(dice::hfe::world::IObject* object);
unsigned int noMobileFlags();
bool noMobilePerformCulling(dice::hfe::world::IObject* object);
}
