// [TEMP] [CHOSEN, not recovered] Access for recorded soldier network replay.
#pragma once
#include "../../BF2/Game/Objects/Networkables/Networkables.h"
namespace retail_seam {
struct NetworkRingState { bool forceFull; int count,head,tail,previous,next; unsigned startBit; };
NetworkRingState networkRingState(const dice::hfe::io::NetworkableBase&);
void setNetworkRingState(dice::hfe::io::NetworkableBase&,const NetworkRingState&);
dice::hfe::SoldierNetworkable::UPDATE* soldierNetworkUpdates(dice::hfe::SoldierNetworkable&);
}
