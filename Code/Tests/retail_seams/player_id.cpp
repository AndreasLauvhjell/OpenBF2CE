// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Scene/Object/PlayerManager.cpp"
#include "player_id.h"

namespace retail_seam {
bool isUint(const std::string& value) { return dice::hfe::world::isUint(value); }
}
