// [TEMP] [CHOSEN, not recovered] Typed replay access to real component state.
#pragma once
#include "../../BF2/Game/Objects/Weapons/AmmoComponents/AmmoComp.h"
#include "../../BF2/Game/Objects/Weapons/GenericFireArm.h"
#include "../../BF2/Game/Objects/Weapons/AmmoComponents/ReplenishingAmmoComp.h"
#include "../../BF2/Game/Objects/Weapons/TargetComponents/TargetComp.h"
#include "../../BF2/Game/Objects/Weapons/DeviationComponents/SoldierDeviationComp.h"
#include "../../BF2/Game/Objects/Weapons/FireComponents/MultiFireComp.h"
#include "../../BF2/Game/Objects/Weapons/FireComponents/ThrownFireComp.h"
#include "../../BF2/Game/Objects/Weapons/RecoilComponents/WeaponBasedRecoilComp.h"
#include "../../BF2/Game/Objects/Projectiles/FollowComponents/DefaultFollowComp.h"
#include "../../BF2/Game/Objects/Projectiles/DetonationComponents/DefaultDetonationComp.h"
#include "../../BF2/Game/Objects/Base/Camera.h"
#include "../../BF2/Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.h"
namespace retail_seam {
struct AmmoState {
    std::vector<int> magazines; // ELF +0x14
    bool pendingSwap;          // +0x20
    unsigned int acceptFire, changeMag, reloadDone, lastFire, autoReloadStart, lastRefill; // +0x24..+0x38
    float refillCarry;         // +0x3C
    int stepsLeft, stepsTotal; // +0x40, +0x44
    dice::hfe::world::ReloadState reloadState; // +0x48
    bool swapped, outOfAmmo, reloadCompleteSignal, reloadSignal, autoReloadPending; // +0x4C..+0x50
    dice::hfe::world::IWeaponObject* linkedWeapon; // +0x54; borrowed
};
void setAmmoState(dice::hfe::world::AmmoComp&, const AmmoState&);
AmmoState ammoState(const dice::hfe::world::AmmoComp&);
// Set cached ticks independently of the authored seconds (including wrap cases).
void setAmmoTicks(dice::hfe::world::AmmoCompTemplate&, int reload, int first, int last, int minimum);
struct WeaponHeatState { float heat, baseline; int tick; }; // ELF +0x1A0, +0x1A4, +0x1A8
void setWeaponHeat(dice::hfe::world::GenericFireArm&, const WeaponHeatState&);
WeaponHeatState weaponHeat(const dice::hfe::world::GenericFireArm&);
// Borrow the player in the real getPlayerByForce handle; clear before its destruction.
void setWeaponForcedPlayer(dice::hfe::world::GenericFireArm&, dice::hfe::world::IPlayer*);
struct ReplenishingState {
    bool stopped, releaseRequired; // ELF +0x6C, +0x6D
    float refreshTimer; // +0x74
    std::vector<dice::hfe::WeakPtr<dice::hfe::world::IObject>> objects; // +0x78
};
void setReplenishingState(dice::hfe::world::ReplenishingAmmoComp&, const ReplenishingState&);
ReplenishingState replenishingState(const dice::hfe::world::ReplenishingAmmoComp&);
// Point, weak target and lock byte: ELF +0x18, +0x2C, +0x30.
void setTargetState(dice::hfe::world::TargetComp&, const dice::hfe::Vec3&,
                    dice::hfe::world::IObject*, bool locked);
void setReplenishingFrequencies(float idle, float active);
void replenishingFrequencies(float& idle, float& active);
struct SoldierDeviationState {
    float turn, speed, misc, pose, zoom; // ELF +0x30..+0x40
    bool zoomed; // +0x44
    float ai; // +0x4C
};
void setSoldierDeviationState(dice::hfe::world::SoldierDeviationComp&, const SoldierDeviationState&);
SoldierDeviationState soldierDeviationState(const dice::hfe::world::SoldierDeviationComp&);
// Owner and barrel objects are borrowed; destroy the component before its owner/template.
dice::hfe::world::MultiFireComp* makeMultiFire(dice::hfe::world::MultiFireCompTemplate*,
                                            dice::hfe::world::IObject* owner);
void destroyMultiFire(dice::hfe::world::MultiFireComp*);
void setMultiBarrels(dice::hfe::world::MultiFireComp&, const std::vector<dice::hfe::world::IObject*>&);
void multiBarrelOrigin(const dice::hfe::world::MultiFireComp&, int index, dice::hfe::Mat4& output);
struct WeaponRecoilState {
    dice::hfe::Vec3 savedPosition; // ELF +0x60
    unsigned int recoilEnd, returnEnd; // +0x6C, +0x70
};
void setWeaponRecoilState(dice::hfe::world::WeaponBasedRecoilComp&, const WeaponRecoilState&);
WeaponRecoilState weaponRecoilState(const dice::hfe::world::WeaponBasedRecoilComp&);
// Set the stored periods directly, independently of the console speed setters.
void setWeaponRecoilPeriods(dice::hfe::world::WeaponBasedRecoilCompTemplate&, float recoil, float returning);
struct CameraRecoilState {
    int viewMode; // ELF +0x1B8
    bool update; // +0x2F4
    float speed, size, horizontal; // +0x2F8, +0x2FC, +0x310
};
void setCameraRecoilState(dice::hfe::world::Camera&, const CameraRecoilState&);
CameraRecoilState cameraRecoilState(const dice::hfe::world::Camera&);
// Raw graph inputs avoid setter-triggered recalculation between replay fields.
void setSoldierRecoilGraph(dice::hfe::world::SoldierBasedRecoilCompTemplate&,
                           int frames, float exponent, float movement, bool goBack);
void calculateSoldierRecoilGraph(dice::hfe::world::SoldierBasedRecoilCompTemplate&);
struct FollowState {
    float yaw, pitch, initialSpeed; // ELF +0x1C, +0x20, +0x2C
    dice::hfe::Vec3 previousSpeed; // +0x34
    unsigned int delay; // +0x28
    bool first, terminal, killDistance; // +0x30, +0x40, +0x41
};
void setFollowState(dice::hfe::world::DefaultFollowComp&, const FollowState&);
FollowState followState(const dice::hfe::world::DefaultFollowComp&);
bool followTarget(dice::hfe::world::DefaultFollowComp&, dice::hfe::world::IObject*);
struct DetonationState {
    float pollTimer, triggerTimer; // ELF +0x24, +0x28
    bool radiusTriggered; // +0x2C
    float armingTimer; // +0x30
};
void setDetonationState(dice::hfe::world::DefaultDetonationComp&, const DetonationState&);
DetonationState detonationState(const dice::hfe::world::DefaultDetonationComp&);
bool checkDetonationTarget(dice::hfe::world::DefaultDetonationComp&, dice::hfe::world::IObject*);
// Mutate only the right/up xyz rows; the full body is still driven by followTarget above.
void followHorizontalBasis(dice::hfe::Mat4&);
#if DEDICATED && !defined(_MSC_VER)
struct FollowIntermediates {
    dice::hfe::Vec3 initialDirection, predictedPosition, direction;
    float arrivalTime, distance; // ELF locals -0x184 and -0x188
};
// The caller supplies both target-position callback answers and sampled velocities.
// Predicted position corresponds to ELF -0x78..-0x70 on the node-present path.
// With no node, position is the first target answer and arrivalTime is an unused fixture zero.
FollowIntermediates followIntermediates(const dice::hfe::Vec3& origin,
    const dice::hfe::Vec3& firstTarget, const dice::hfe::Vec3& secondTarget,
    const dice::hfe::Vec3& projectileVelocity, const dice::hfe::Vec3& targetVelocity,
    float predictionFactor, bool targetNodePresent = true);
#endif
// launchThrown executes FireComp::launchProjectile(-1) first. For tail-only replay,
// use batchSize=0, preseed getFiredProjectiles(), and override getProjectileOrigin.
// Owner/projectile/template are borrowed and must outlive the component.
void setThrownStrength(dice::hfe::world::ThrownFireComp&, float); // ELF +0x12C
void setThrownProjectileSeed(dice::hfe::world::IObject&, unsigned int); // ELF +0x10; restored by caller
bool launchThrown(dice::hfe::world::ThrownFireComp&);
}
