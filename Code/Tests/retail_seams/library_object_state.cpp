// [TEMP] [CHOSEN, not recovered] No overrides or arithmetic; calls execute real engine bodies.
#include "library_object_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
using Vehicles=UAVVehicle*[2];
RETAIL_MEMBER(LibraryVehicles,UAVVehicleManager,Vehicles,m_uavVehicles)
RETAIL_MEMBER(LibraryTurnRate,UAVVehicle,float,m_turnRate)
RETAIL_MEMBER(LibraryTeam,UAVVehicle,int,m_team)
RETAIL_MEMBER(LibraryDirection,GrapplingHookRope,dice::hfe::Vec3,m_creationDirection)
struct LibraryAttachAngle { using Type=RopeAngleScalar (GrapplingHookRope::*)(int);friend Type member(LibraryAttachAngle); };
template struct Expose<LibraryAttachAngle,&GrapplingHookRope::findAttachAngle>;
RETAIL_MEMBER(LibraryHeading,AntennaObject,float,m_heading)
} using namespace access;
UAVVehicle*& libraryUAV(UAVVehicleManager& o,int team) { return (o.*member(LibraryVehicles{}))[team-1]; }
float libraryUAVTurnRate(const UAVVehicle& o) { return o.*member(LibraryTurnRate{}); }
int libraryUAVTeam(const UAVVehicle& o) { return o.*member(LibraryTeam{}); }
dice::hfe::Vec3& libraryRopeDirection(GrapplingHookRope& o) { return o.*member(LibraryDirection{}); }
RopeAngleScalar libraryRopeAttachAngle(GrapplingHookRope& o,int segment) { return (o.*member(LibraryAttachAngle{}))(segment); }
float& libraryAntennaHeading(AntennaObject& o) { return o.*member(LibraryHeading{}); }
}
