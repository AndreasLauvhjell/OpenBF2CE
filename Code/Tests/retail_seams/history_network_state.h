// [TEMP] [CHOSEN, not recovered] Raw state for recorded history/codec replays.
#pragma once
#include "soldier_network_state.h"
#include "../../BF2/Game/Objects/Networkables/ControlPointNetworkable.h"
#include "../../BF2/Game/Objects/Game/OverheadCamera.h"
namespace retail_seam {
int destroyableHealth(const dice::hfe::DestroyableObjectNetworkable&,unsigned slot); // record +08: signed integer
void setDestroyableHealth(dice::hfe::DestroyableObjectNetworkable&,unsigned slot,int);
void setOverheadMotion(dice::hfe::world::OverheadCamera&,float scale,const dice::hfe::Vec3& pan,int team); // +1F8/+1FC/+20C
dice::hfe::Vec3 overheadMotion(const dice::hfe::world::OverheadCamera&);
float exchangeOverheadPositionLimit(float); // 08AAE89C -> overheadCamera-maxPositionDelta
dice::hfe::ControlPointNetworkable::BaseLine* controlPointHistory(dice::hfe::ControlPointNetworkable&);
}
