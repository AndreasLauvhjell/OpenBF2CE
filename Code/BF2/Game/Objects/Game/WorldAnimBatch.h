// [CHOSEN, not recovered] openbf2.mt.worldAnimJobs (client): the soldiers' animation systems are updated on the job pool
// during ObjectManager::handleFrameUpdates.
//
// Retail updates each soldier's animation systems inside the soldier's own frame update. With the switch on, the soldier
// computes its movement, pose and weapon inputs at that point as before, and only the playback step of its own systems is
// collected. The steps then run side by side. Code that touches a collected system earlier (a weapon that sets a trigger
// message, another soldier in the same vehicle) first runs everything collected so far (AnimationSystem::settle), so it
// sees the same state as with the switch off. The sound and effect messages of the animations are sent by the game thread
// afterwards, in the order of the soldiers.
#ifndef GAME_OBJECTS_GAME_WORLDANIMBATCH_H
#define GAME_OBJECTS_GAME_WORLDANIMBATCH_H

#include "../../../Math/Vec3.h"

namespace dice {
namespace anim { class IAnimationSystem; }
namespace hfe {
namespace world {

class IObject;

namespace worldanim {

struct Step
{
    IObject*                object;         // the soldier
    anim::IAnimationSystem* active;
    IObject*                item;           // with itemSystem
    anim::IAnimationSystem* itemSystem;     // may be 0
    IObject*                vehicle;        // with vehicleSystem
    anim::IAnimationSystem* vehicleSystem;  // may be 0
    float                   dt;
    float                   movementDt;
    bool                    syncItemMovement;
    bool                    hasWeapon;      // zoom and firing messages apply
    bool                    weaponZoom;
    bool                    weaponFiring;
};

/// The frame-update walk starts and ends. Game thread only.
void begin();
void end();

/// False: no walk is collecting, the caller updates the systems at once.
bool collecting();
void add(const Step& step);

/// The playback step of one soldier, as Soldier::updateAnimationSystems does it. Also used with the switch off.
void run(const Step& step);

} // namespace worldanim
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_WORLDANIMBATCH_H
