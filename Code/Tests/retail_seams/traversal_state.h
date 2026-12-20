// [TEMP] [CHOSEN, not recovered] Access to traversal state for instruction replay.
#pragma once
#include "../../BF2/Game/Objects/Game/GrapplingHookRope.h"
#include "../../BF2/Game/Objects/Game/LadderContainer.h"
#include "../../BF2/Math/Vec3.h"
#include <vector>
namespace dice { namespace hfe { namespace world {
class Ladder; class Zipline; class ZiplineContainer; class GrapplingHookRope;
class GrapplingHookRopeContainer; class TurnableRemoteControlledObject; class IObject;
struct RopeParticle; class RopeLink;
} } }
namespace retail_seam {
struct RopeSimulationState {
    std::vector<dice::hfe::world::RopeParticle> particles;
    std::vector<dice::hfe::world::RopeLink*> links;
    dice::hfe::Vec3 force;
    float dt,damping,restSquared;
    bool awake;
};
RopeSimulationState ropeSimulationState(const dice::hfe::world::GrapplingHookRope&);
void setRopeSimulationState(dice::hfe::world::GrapplingHookRope&,const RopeSimulationState&);
void ropeDoPhysics(dice::hfe::world::GrapplingHookRope&);
void ropeConstrain(dice::hfe::world::GrapplingHookRope&);
void ropeHookCollision(dice::hfe::world::GrapplingHookRope&,int);
void ropeParticleCollision(dice::hfe::world::GrapplingHookRope&,unsigned,int);
void ropeLinkCollision(dice::hfe::world::GrapplingHookRope&);
void ropeTimers(dice::hfe::world::GrapplingHookRope&,float);
void ropePullBack(dice::hfe::world::GrapplingHookRope&);
dice::hfe::Vec3 ropeDismount(dice::hfe::world::GrapplingHookRope&,
    const dice::hfe::Vec3&,const dice::hfe::Vec3&,const dice::hfe::world::RopeLink&);
void setLadderBounds(dice::hfe::world::Ladder&,float height,float top,float bottom);
void setContainerLadder(dice::hfe::world::LadderContainer&,dice::hfe::world::Ladder*);
// Access added for the container, zipline and remote-control replays.
void setLadderBounds(dice::hfe::world::Ladder&,float height,float top,float bottom,float realBottom);
void setZiplineEndpoints(dice::hfe::world::Zipline&,const dice::hfe::Vec3&,const dice::hfe::Vec3&);
void setZiplineTraversal(dice::hfe::world::ZiplineContainer&,const dice::hfe::Vec3&,const dice::hfe::Vec3&);
dice::hfe::Vec3& accumulatedZiplineMotion(dice::hfe::world::ZiplineContainer&);
std::vector<dice::hfe::world::RopeParticle>& ropeParticles(dice::hfe::world::GrapplingHookRope&);
std::vector<dice::hfe::world::RopeLink*>& ropeLinks(dice::hfe::world::GrapplingHookRope&);
void setRopeCreation(dice::hfe::world::GrapplingHookRope&,float,const dice::hfe::Vec3&);
void throwRope(dice::hfe::world::GrapplingHookRope&);
void dropRope(dice::hfe::world::GrapplingHookRope&);
int ropeHeightIndex(dice::hfe::world::GrapplingHookRope&,unsigned index,int direction,float height,float minimum,float maximum);
float ropeSegmentStep(const dice::hfe::world::GrapplingHookRopeContainer&);
void setRemoteHost(dice::hfe::world::TurnableRemoteControlledObject&,dice::hfe::world::IObject*,const dice::hfe::Vec3& lastRotation);
dice::hfe::Vec3 remoteLastRotation(const dice::hfe::world::TurnableRemoteControlledObject&);
}
