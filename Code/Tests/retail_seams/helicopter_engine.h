// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
namespace dice { namespace hfe { namespace world { class IObject; } } }
namespace retail_seam { dice::hfe::world::IObject* findHelicopterMainEngineObject(dice::hfe::world::IObject* object); }
