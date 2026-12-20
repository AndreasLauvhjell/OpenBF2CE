// [TEMP] [CHOSEN, not recovered] Scalar baseline access for recorded wire replay.
#pragma once
#include "../../BF2/Game/Objects/Networkables/Networkables.h"
#include "../../BF2/Game/Objects/Networkables/ControlPointNetworkable.h"
namespace retail_seam {
// Both rings are owned by their production objects; never install borrowed allocations.
dice::hfe::SpringNetworkable::BaseLine* springBaselines(dice::hfe::SpringNetworkable&); // +58
dice::hfe::ControlPointNetworkable::BaseLine* controlPointBaselines(dice::hfe::ControlPointNetworkable&); // +54
}
