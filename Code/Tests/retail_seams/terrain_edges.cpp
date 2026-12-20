// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTerrain.cpp"
#include "terrain_edges.h"

namespace retail_seam {
int edgesSize(int x, int z) { return dice::hfe::ai::edgesSize(x, z); }
}
