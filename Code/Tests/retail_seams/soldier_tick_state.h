// [TEMP] [CHOSEN, not recovered] Borrowed state for real input and animation replays.
#pragma once
#include "soldier_state.h"
#include "../../BF2/Game/Objects/Game/PlayerControlObject.h"
namespace retail_seam {
std::vector<IObject*>& controlWeapons(PlayerControlObject&); // ELF +194
unsigned& controlUnmannedTick(PlayerControlObject&); // +2A0
int*& controlOccupyingPlayer(PlayerControlObject&); // +158; borrowed weak control block
float& controlListenerObstruction(PlayerControlObject&); // +288
float& controlUpdateTimeout(PlayerControlObject&); // +14C
dice::hfe::SprintState& controlSprintState(PlayerControlObject&); // +260
bool& controlUnmannedInputEnabled(PlayerControlObject&); // +3B8
void*& controlAmbientSound(PlayerControlObject&); // +280
void*& controlDamagedSound(PlayerControlObject&); // +284
void*& controlSelectedSound(PlayerControlObject&); // +27C
struct ControlInputTuning { float time,minor,major; }; // 08AAD5D8/DC/E0
ControlInputTuning exchangeControlInputTuning(const ControlInputTuning&);
// Restore borrowed animation systems and weak control blocks before destroying the soldier.
dice::anim::IAnimationSystem*& soldierFirstPersonSystem(Soldier&); // +258
dice::anim::IAnimationSystem*& soldierThirdPersonSystem(Soldier&); // +260
void*& soldierUsedVehicle(Soldier&); // +1D4
int& soldierManDownStorage(Soldier&); // +2B4; message writes change only its low byte
int& soldierMedicCalls(Soldier&); // +2C4
float& soldierWeaponEnableTime(Soldier&); // +228
bool soldierJumpPredicate(IObject*); // Real anonymous predicate, ELF 081B8450
struct SoldierFrameState {
    Vec3 position,rotation,targetRotation; // +318/+324/+330
    bool deploying,deployLatch; // +37D/+384
    float deployTimer; // +380
};
SoldierFrameState soldierFrameState(const Soldier&);
void setSoldierFrameState(Soldier&,const SoldierFrameState&);
struct SoldierFrameTuning { float positionRate,rotationRate; }; // 08AAD8B8/BC
SoldierFrameTuning exchangeSoldierFrameTuning(const SoldierFrameTuning&);
}
