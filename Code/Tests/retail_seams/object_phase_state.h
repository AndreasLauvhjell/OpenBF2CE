// [TEMP] [CHOSEN, not recovered] Borrowed access to live object tick receivers.
#pragma once
#include "../../BF2/Game/Objects/Base/Camera.h"
#include "../../BF2/Game/Objects/Game/ObjectSpawner.h"
#include "../../BF2/Game/Objects/Game/Soldier.h"
#include "../../BF2/Sound/WheelSound.h"
namespace retail_seam {
struct CameraPhaseState { bool enabled; float speed, size, phase, value; };
CameraPhaseState cameraPhaseState(const dice::hfe::world::Camera&);
void setCameraPhaseState(dice::hfe::world::Camera&, const CameraPhaseState&);
float spawnerDelay(const dice::hfe::world::ObjectSpawner&);
void calculateSpawnerDelay(dice::hfe::world::ObjectSpawner&);
float wheelValue(const dice::hfe::WheelSound&);
// The sound is borrowed; restore the previous pointer before receiver teardown.
dice::hfe::ISound* exchangeWheelSound(dice::hfe::WheelSound&, dice::hfe::ISound*);
void updateWheelSound(dice::hfe::WheelSound&, float);
void setSoldierRecoilItem(dice::hfe::world::Soldier&, int);
// Requires a fully constructed soldier and valid borrowed item collaborators.
bf2x87::Real soldierPitchRecoil(dice::hfe::world::Soldier&);
}
