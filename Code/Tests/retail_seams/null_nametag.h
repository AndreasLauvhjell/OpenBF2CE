// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include "../../BF2/Game/SingletonServer.h"
namespace retail_seam {
dice::hfe::INametagManager* makeNullNametagManager();
// Ends the concrete lifetime without freeing storage; destroy does both.
void destructNullNametagManager(dice::hfe::INametagManager* manager);
void destroyNullNametagManager(dice::hfe::INametagManager* manager);
bool nullNametagAddTarget(dice::hfe::INametagManager* manager, dice::hfe::world::TargetObject* object);
void* nullNametagRenderer(dice::hfe::INametagManager* manager);
void* nullOrderMarkertagRenderer(dice::hfe::INametagManager* manager);
bool nullNametagTestAngle(const dice::hfe::INametagManager* manager, dice::hfe::world::IObject* object, float angle);
}
