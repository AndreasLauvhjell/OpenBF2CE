// Object-component interface exposing an engine firearm to the AI.
// [INFERRED] Return types are derived from implementations. Preserve overload declaration order;
// MSVC reverses the createInformation pair when laying out the virtual table.
// [INFERRED] Source placement.

#ifndef AI_AIINTERFACE_BFKNOWLEDGE_IWEAPON_H
#define AI_AIINTERFACE_BFKNOWLEDGE_IWEAPON_H

#include <string>

#include "AIAdapterTypes.h"
#include "SoldierPose.h"
#include "../../../Game/Objects/IObjectComponent.h"

namespace dice {
namespace hfe {
namespace ai {

class IAIObject;

// [CHOSEN, not recovered] Own-use bot sniper tuning (mod/bot-sniper, no upstream issue). The AI
// image fills this for the weapon it is about to fire; the engine reads it when the shot leaves
// the weapon. `scale` multiplies the bot's AI deviation and the co-op difficulty deviation; it is
// 1 for every weapon except a zoomed sniper-kit weapon. `distance` is the target distance at the
// trigger and `holdDistance` the weapon's preferred range; both are negative when the shot is not
// a sniper shot.
struct SniperShotInfo
{
    float scale;
    float distance;
    float holdDistance;
    // The sniper aim override last applied by the aiming action, (kept for diagnostics): the target's
    // SoldierPose (0 when the retail aim point was used) and the aim height above its origin.
    int aimPose;
    float aimHeight;
    // Filled by the engine on every getSniperShotInfo: openbf2.sv.botSnipersGoForHeadshots.
    bool aimHead;
    // Wait-for-zoom state kept by the AI image across fire triggers: whether the weapon was zoomed
    // at the last trigger, how many times a fire press was held back for the zoom (for the shot
    // log), and the game time the current wait began (negative when not waiting).
    bool zoomed;
    int heldFires;
    double zoomWaitSince;
    // Waits that lasted longer than aiSettings.sniperZoomWaitMax (still held, only counted).
    int zoomTimeouts;
    bool zoomWaitCounted;
    // The shooter's SoldierPose at the last fire trigger, (kept for diagnostics).
    int ownPose;
    // Bounded forced stop kept by the AI image: active while gameTime < forcedStopUntil, not
    // restarted before stopCooldownUntil; forcedStops counts them (for diagnostics).
    double forcedStopUntil;
    double stopCooldownUntil;
    int forcedStops;
    // Times the requested prone pose fell back to crouch after sniperPoseWaitMax, and whether
    // the fallback is active now.
    int poseFallbacks;
    bool poseFallbackActive;
    // Times a standing sniper was allowed to fire after sniperStandFallbackTime, and whether that
    // fallback is active now.
    int standFallbacks;
    bool standFallbackActive;
    // Own zoom press for a steady sniper whose plan does not zoom: when the zoom-only wait began,
    // the last press, whether the press is still held this tick, and the number of presses.
    double zoomOnlySince;
    double lastZoomPress;
    bool zoomPressHeld;
    int zoomPresses;
};

class IWeapon : public world::IObjectComponent
{
public:
    virtual ~IWeapon() {}                                                       // +0x38/+0x3C

    virtual bool update() = 0;                                                  // +0x40 (WeaponObject: true)
    virtual unsigned int getInformation(int side, int ownSide) = 0;             // +0x44
    virtual unsigned int createInformation(int side, int ownSide) = 0;          // +0x48
    virtual unsigned int createInformation(double time, int side, int ownSide) = 0;   // +0x4C
    virtual void deleteInformation(int side) = 0;                               // +0x50
    virtual void deleteAllInformation() = 0;                                    // +0x54
    virtual const Mat4& getAbsoluteTransformation() const = 0;                  // +0x58
    virtual const Vec3& getPosition() const = 0;                                // +0x5C
    virtual const Mat4& getProjectileOrigin() = 0;                              // +0x60
    virtual int getWeaponActivate() const = 0;                                  // +0x64
    virtual int getWeaponFire() const = 0;                                      // +0x68
    virtual int getWeaponZoom() const = 0;                                      // +0x6C
    virtual int getWeaponAltFire() const = 0;                                   // +0x70
    virtual bool isZoomed() const = 0;                                          // +0x74
    virtual int getWeaponState() const = 0;                                     // +0x78
    virtual float getDrag() const = 0;                                          // +0x7C
    virtual float getGravityModifier() const = 0;                               // +0x80
    virtual float getExitVelocity() const = 0;                                  // +0x84
    virtual float getMinRange() const = 0;                                      // +0x88
    virtual float getMaxRange() const = 0;                                      // +0x8C
    virtual float getOptimalRangePercentage() const = 0;                        // +0x90
    virtual SoldierPose getFiringPose() const = 0;                              // +0x94
    virtual float getAllowedDeviation() const = 0;                              // +0x98
    virtual bool getFiresThroughTransparent() const = 0;                        // +0x9C
    virtual const int* getStrengths() const = 0;                                // +0xA0
    virtual int getStrength(int index) const = 0;                               // +0xA4
    virtual float getExplosionRadius() const = 0;                               // +0xA8
    virtual bool getIsThrown() const = 0;                                       // +0xAC
    virtual bool useAimerOnly() const = 0;                                      // +0xB0
    virtual int getFireRate() const = 0;                                        // +0xB4
    virtual int getAmmo() const = 0;                                            // +0xB8
    virtual int getCurrentAmmo() const = 0;                                     // +0xBC
    virtual int getAmmoInMag(int mag) const = 0;                                // +0xC0
    virtual int getMaxAmmo() const = 0;                                         // +0xC4
    virtual int getMaxAmmoInMag() const = 0;                                    // +0xC8
    virtual int getNumberOfMags() const = 0;                                    // +0xCC
    virtual bool hasAutoReload() const = 0;                                     // +0xD0
    virtual float getReloadTime() const = 0;                                    // +0xD4
    virtual bool refillAmmo(float fraction) = 0;                                // +0xD8
    virtual int getWeaponType() const = 0;                                      // +0xDC
    virtual int getWeaponGuidingSystem() const = 0;                             // +0xE0
    virtual void setTimeOfFiring(double time) = 0;                              // +0xE4
    virtual double getTimeOfFiring() const = 0;                                 // +0xE8
    virtual bool getBurst() const = 0;                                          // +0xEC
    virtual bool getIndirect() const = 0;                                       // +0xF0
    virtual float getHeat() const = 0;                                          // +0xF4
    virtual bool hasHeat() const = 0;                                           // +0xF8
    virtual bool usesHeat() const = 0;                                          // +0xFC
    virtual bool isReadyToFire() const = 0;                                     // +0x100
    virtual bool setFakeFire(bool fake) = 0;                                    // +0x104
    virtual bool getFakeFire() const = 0;                                       // +0x108
    virtual float getSoundSphereRadius() const = 0;                             // +0x10C
    virtual int getProjectileMaterial() const = 0;                              // +0x110
    virtual float getReplenishRadius() const = 0;                               // +0x114
    virtual void setBotSkill(float skill, double since, float scale) = 0;       // +0x118
    virtual world::IObject* getProjectile() const = 0;                          // +0x11C
    virtual bool setTarget(unsigned int targetId) = 0;                          // +0x120
    virtual bool hasTargetLocked() const = 0;                                   // +0x124
    virtual IAIObject* getLockedTarget() const = 0;                             // +0x128
    virtual const std::string& getName() const = 0;                             // +0x12C

    // [CHOSEN, not recovered] Appended after the retail slots so every recovered offset above
    // stays put on PE and ELF. An AI image built with these slots needs an engine built with
    // them: the retail engine's vtable ends at getName.
    virtual void setSniperShotInfo(const SniperShotInfo& info) = 0;            // +0x130 (PE)
    virtual const SniperShotInfo& getSniperShotInfo() const = 0;                // +0x134 (PE)
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_BFKNOWLEDGE_IWEAPON_H
