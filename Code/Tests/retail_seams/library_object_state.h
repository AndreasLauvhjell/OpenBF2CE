// [TEMP] [CHOSEN, not recovered] Field access for production library-call replay.
#pragma once
#include "../../BF2/Game/Objects/Game/UAVVehicleManager.h"
#include "../../BF2/Game/Objects/Game/UAVVehicle.h"
#include "../../BF2/Game/Objects/Game/AntennaObject.h"
#include "../../BF2/Game/Objects/Game/GrapplingHookRope.h"
namespace retail_seam {
dice::hfe::world::UAVVehicle*& libraryUAV(dice::hfe::world::UAVVehicleManager&,int team);
float libraryUAVTurnRate(const dice::hfe::world::UAVVehicle&);
int libraryUAVTeam(const dice::hfe::world::UAVVehicle&);
dice::hfe::Vec3& libraryRopeDirection(dice::hfe::world::GrapplingHookRope&);
dice::hfe::world::RopeAngleScalar libraryRopeAttachAngle(dice::hfe::world::GrapplingHookRope&,int segment);
float& libraryAntennaHeading(dice::hfe::world::AntennaObject&);
}
