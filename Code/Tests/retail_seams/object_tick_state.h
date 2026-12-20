// [TEMP] [CHOSEN, not recovered] Typed access to production object tick state.
#pragma once
#include "../../BF2/Game/Objects/Game/ControlPoint.h"
#include "../../BF2/Game/Objects/Game/TargetObject.h"
#include "../../BF2/Game/Objects/Game/Trigger.h"
#include "../../BF2/Game/Objects/Game/SupplyDepot.h"
#include "../../BF2/Game/Objects/Visual/LightSource.h"
#include "../../BF2/Math/Math.h"
namespace retail_seam {
float& proportionalValue(dice::hfe::PController&);
float& captureCounter(dice::hfe::world::ControlPoint&);
float& captureRate(dice::hfe::world::ControlPoint&);
float& captureTime(dice::hfe::world::ControlPoint&);
float& capturePole(dice::hfe::world::ControlPoint&);
void captureLimits(dice::hfe::world::ControlPointTemplate&,const dice::hfe::Vec2&);
void captureFlag(dice::hfe::world::ControlPoint&,dice::hfe::world::IObject*);
int& triggerSeed(dice::hfe::world::Trigger&);
int& triggerStamp(dice::hfe::world::Trigger&);
void targetState(dice::hfe::world::TargetObject&,int id,bool active,bool registered,unsigned int tick,int empty);
void targetLifetime(dice::hfe::world::TargetObjectTemplate&,float seconds,int ticks);
bool targetNotifies(dice::hfe::world::TargetObject&);
float& depotTime(dice::hfe::world::SupplyDepot&);
std::vector<float>& depotAmmo(dice::hfe::world::SupplyDepot&);
std::vector<float>& depotAmmoTime(dice::hfe::world::SupplyDepot&);
bool& lightDirty(dice::hfe::world::LightSource&);
struct ConfigResult { bool valid; float scalar; dice::hfe::Vec3 vector; std::string text; };
ConfigResult configScalar(const char*);
ConfigResult configVector(const char*);
}
