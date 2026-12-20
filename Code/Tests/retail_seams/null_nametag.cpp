// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Game/SingletonServer.cpp"
#include "null_nametag.h"

namespace retail_seam {
dice::hfe::INametagManager* makeNullNametagManager() { return new dice::hfe::NullNametagManager; }
void destructNullNametagManager(dice::hfe::INametagManager* manager)
{ static_cast<dice::hfe::NullNametagManager*>(manager)->~NullNametagManager(); }
void destroyNullNametagManager(dice::hfe::INametagManager* manager)
{ delete static_cast<dice::hfe::NullNametagManager*>(manager); }
bool nullNametagAddTarget(dice::hfe::INametagManager* manager, dice::hfe::world::TargetObject* object)
{ return static_cast<dice::hfe::NullNametagManager*>(manager)->addTouchItem(object); }
void* nullNametagRenderer(dice::hfe::INametagManager* manager)
{ return static_cast<dice::hfe::NullNametagManager*>(manager)->getNametagRenderer(); }
void* nullOrderMarkertagRenderer(dice::hfe::INametagManager* manager)
{ return static_cast<dice::hfe::NullNametagManager*>(manager)->getOrderMarkertagRenderer(); }
bool nullNametagTestAngle(const dice::hfe::INametagManager* manager, dice::hfe::world::IObject* object, float angle)
{ return static_cast<const dice::hfe::NullNametagManager*>(manager)->testAngleToCrosshair(object, angle); }
}
