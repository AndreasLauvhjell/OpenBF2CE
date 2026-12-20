// [TEMP] [CHOSEN, not recovered] Recorded remote-mission and zipline deployment state.
#pragma once
#include "../../BF2/Game/Objects/Game/TurnableRemoteControlledObject.h"
#include "../../BF2/Game/Objects/RemoteControlledObjectTemplate.h"
#include "../../BF2/Game/Objects/Game/Zipline.h"
namespace retail_seam {
struct MissionState {
    dice::hfe::Vec3 target,forward,lastRotation; // +158/+164/+188
    int sign,projectionAxis,rotationAxis,fixedAxis,status; // +170/+174/+178/+17C/+194
    float targetAngle,previousAngle; // +180/+184
};
MissionState missionState(const dice::hfe::world::TurnableRemoteControlledObject&);
void setMissionState(dice::hfe::world::TurnableRemoteControlledObject&,const MissionState&);
void setMissionOwner(dice::hfe::world::TurnableRemoteControlledObject&,dice::hfe::world::IObject*); // RCO +148
void setMissionTemplate(dice::hfe::world::TurnableRemoteControlledObjectTemplate&,int,float); // +180/+1A0
struct ZiplineDeploymentState {
    dice::hfe::Vec3 start,end; // +164/+170
    dice::hfe::world::ZiplineRope* rope; // +148, borrowed inspection only
    bool deployed; // +17D
};
ZiplineDeploymentState ziplineDeploymentState(const dice::hfe::world::Zipline&);
}
