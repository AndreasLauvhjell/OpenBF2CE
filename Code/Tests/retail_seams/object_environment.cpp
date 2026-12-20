// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/AI/AIInterface/BFKnowledge/BFObjectEnvironment.cpp"
#include "object_environment.h"

template void dice::hfe::ai::insert_in_triple<int>(dice::hfe::ai::triple<int, int, int>&, int, const int&);
namespace retail_seam {
void insertInTriple(dice::hfe::ai::triple<int, int, int>& value, int index, const int& element)
{ dice::hfe::ai::insert_in_triple<int>(value, index, element); }
}
