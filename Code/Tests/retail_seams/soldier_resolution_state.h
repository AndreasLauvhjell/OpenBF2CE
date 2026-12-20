// [TEMP] [CHOSEN, not recovered] Borrowed candidate vectors for recorded replays.
#pragma once
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include <vector>
namespace retail_seam {
std::vector<dice::hfe::world::IObject*>& soldierResolutionCandidates(); // ELF 08ABAC00
std::vector<dice::hfe::world::IObject*>& soldierResolutionObjects(); // ELF 08ABABF4
int exchangeSoldierBoxPrefilter(int); // ELF 08ABABD0 indirection
}
