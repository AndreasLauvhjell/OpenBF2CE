// Registers firearm and weapon-component console properties in startup declaration order.
// projectileTemplate stores the name and clears the cached pointer, allowing later precaching to reserve projectile IDs.
// Original translation-unit placement is [INFERRED].

#include <cstdlib>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>

#include "../FireCompTemplate.h"
#include "../ExplosivesFireCompTemplate.h"
#include "../GenericFireArmTemplate.h"
#include "../ItemTemplate.h"
#include "../SingleFireCompTemplate.h"
#include "../ThrownFireCompTemplate.h"
#include "../AmmoCompTemplate.h"
#include "FireComponents/FireComp.h"
#include "FireComponents/LPFireComp.h"
#include "FireComponents/MultiFireComp.h"
#include "AmmoComponents/ReplenishingAmmoComp.h"
#include "AnimationComponents/DefaultAnimationComp.h"
#include "DeviationComponents/TargetDeviationComp.h"
#include "DeviationComponents/SimpleDeviationComp.h"
#include "DeviationComponents/SoldierDeviationComp.h"
#include "RecoilComponents/SoldierBasedRecoilComp.h"
#include "RecoilComponents/WeaponBasedRecoilComp.h"
#include "SoundComponents/DefaultSoundComp.h"
#include "TargetComponents/LPTargetComp.h"
#include "TargetComponents/MultiFireArmTargetComp.h"
#include "TargetComponents/SimpleTargetComp.h"
#include "ZoomComponents/DefaultZoomComp.h"
#include "ZoomComponents/ToggleCameraComp.h"
#include "../ICameraObject.h"
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/Ids.h"
#include "../../../Core/StringUtil.h"
#include "../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplate

namespace dice {
namespace hfe {
namespace world {

// BF2.exe 0x506AD7/0x509B12: one-character numbers normalize through the writer;
// unknown names leave the destination untouched. The comparison is case-insensitive.
std::ostream& operator<<(std::ostream& stream, CameraViewMode mode)
{
    static const char* const names[] = {"CVMFirstPerson", "CVMInside", "CVMNose", "CVMChase",
        "CVMFrontChase", "CVMFlyBy", "CVMTrace", "CVMExternTrace"};
    const unsigned int index = static_cast<unsigned int>(mode);
    if (index < 8) stream << names[index];
    return stream;
}

std::istream& operator>>(std::istream& stream, CameraViewMode& mode)
{
    std::string token;
    stream >> token;
    if (token.size() == 1)
    {
        std::ostringstream text;
        text << static_cast<CameraViewMode>(std::atoi(token.c_str()));
        token = text.str();
    }
    static const char* const names[] = {"CVMFirstPerson", "CVMInside", "CVMNose", "CVMChase",
        "CVMFrontChase", "CVMFlyBy", "CVMTrace", "CVMExternTrace"};
    for (int i = 0; i < 8; ++i)
        if (equalsIgnoreCase(token, names[i])) { mode = static_cast<CameraViewMode>(i); break; }
    return stream;
}

// /0x8580020 and 0x85803F0/0x8580450.  These enum stream pairs are part of this
// weapons-vocabulary TU in retail.  The readers intentionally leave an unknown token unchanged
// and accept a one-character numeric spelling by round-tripping it through the matching writer.
std::ostream& operator<<(std::ostream& stream, WeaponTrigger trigger)
{
    switch (trigger)
    {
    case WTPostFire:     stream << "WTPostFire";     break;
    case WTFireComplete: stream << "WTFireComplete"; break;
    case WTReload:       stream << "WTReload";       break;
    default:                                            break;
    }
    return stream;
}

std::istream& operator>>(std::istream& stream, WeaponTrigger& trigger)
{
    std::string token;
    stream >> token;
    if (token.length() == 1)
    {
        std::ostringstream normalized;
        normalized << static_cast<WeaponTrigger>(std::atoi(token.c_str()));
        token = normalized.str();
    }

    if (equalsIgnoreCase(token, "WTPostFire"))
        trigger = WTPostFire;
    else if (equalsIgnoreCase(token, "WTReload"))
        trigger = WTReload;
    else if (equalsIgnoreCase(token, "WTFireComplete"))
        trigger = WTFireComplete;
    return stream;
}

std::ostream& operator<<(std::ostream& stream, WeaponAction action)
{
    switch (action)
    {
    case WAShow: stream << "WAShow"; break;
    case WAHide: stream << "WAHide"; break;
    case WADrop: stream << "WADrop"; break;
    default:                         break;
    }
    return stream;
}

std::istream& operator>>(std::istream& stream, WeaponAction& action)
{
    std::string token;
    stream >> token;
    if (token.length() == 1)
    {
        std::ostringstream normalized;
        normalized << static_cast<WeaponAction>(std::atoi(token.c_str()));
        token = normalized.str();
    }

    if (equalsIgnoreCase(token, "WAShow"))
        action = WAShow;
    else if (equalsIgnoreCase(token, "WAHide"))
        action = WAHide;
    else if (equalsIgnoreCase(token, "WADrop"))
        action = WADrop;
    return stream;
}

// /0x8580D30. As with the weapon action/trigger readers above, retail accepts a
// one-character numeric spelling by normalising it through the matching writer first; an unknown
// token leaves the destination unchanged.
std::ostream& operator<<(std::ostream& stream, ReplenishingType type)
{
    switch (type)
    {
    case RTHeal: stream << "RTHeal"; break;
    case RTAmmo: stream << "RTAmmo"; break;
    default:                         break;
    }
    return stream;
}

// BF2.exe 0x005098BF.
std::istream& operator>>(std::istream& stream, ReplenishingType& type)
{
    std::string token;
    stream >> token;
    if (token.length() == 1)
    {
        std::ostringstream normalized;
        normalized << static_cast<ReplenishingType>(std::atoi(token.c_str()));
        token = normalized.str();
    }

    if (equalsIgnoreCase(token, "RTHeal"))
        type = RTHeal;
    else if (equalsIgnoreCase(token, "RTAmmo"))
        type = RTAmmo;
    return stream;
}

namespace {

// Weapon bindings join the shared BF object-template list; no separate weapons module registers a list.
// Keep this tag equal to the one registered by GameLogicObjTemplBFModule.
const char* const kWeaponConsoleTag = "world.objTemplGame";

GenericFireArmTemplate* activeFireArm()
{
    return static_cast<GenericFireArmTemplate*>(getActiveTemplate(CID_GenericFireArmTemplate));
}

IItemTemplate* activeFireArmItemTemplate()
{
    // The PE executors explicitly adjust to the secondary IItemTemplate face. The ELF emits the
    // equivalent calls through GenericFireArmTemplate's appended primary override slots; this
    // source spelling preserves the PE dispatch while reaching the same four retail bodies.
    return static_cast<IItemTemplate*>(activeFireArm());
}

ItemTemplate* activeItemTemplate()
{
    return static_cast<ItemTemplate*>(getActiveTemplate(CID_ItemTemplate));
}

FireCompTemplate* activeFireCompTemplate()
{
    return static_cast<FireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_FireCompTemplate));
}

SingleFireCompTemplate* activeSingleFireCompTemplate()
{
    return static_cast<SingleFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_SingleFireCompTemplate));
}

ThrownFireCompTemplate* activeThrownFireCompTemplate()
{
    return static_cast<ThrownFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_ThrownFireCompTemplate));
}

ExplosivesFireCompTemplate* activeExplosivesFireCompTemplate()
{
    return static_cast<ExplosivesFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_ExplosivesFireCompTemplate));
}

MultiFireCompTemplate* activeMultiFireCompTemplate()
{
    return static_cast<MultiFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_MultiFireCompTemplate));
}

LPFireCompTemplate* activeLPFireCompTemplate()
{
    return static_cast<LPFireCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFireCompTemplate, CID_LPFireCompTemplate));
}

AmmoCompTemplate* activeAmmoCompTemplate()
{
    return static_cast<AmmoCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponAmmoCompTemplate, CID_AmmoCompTemplate));
}

ReplenishingAmmoCompTemplate* activeReplenishingAmmoCompTemplate()
{
    return static_cast<ReplenishingAmmoCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponAmmoCompTemplate,
                                   CID_ReplenishingAmmoCompTemplate));
}

ZoomCompTemplate* activeZoomCompTemplate()
{
    return static_cast<ZoomCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponZoomCompTemplate, CID_ZoomCompTemplate));
}

DefaultZoomCompTemplate* activeDefaultZoomCompTemplate()
{
    return static_cast<DefaultZoomCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponZoomCompTemplate, CID_DefaultZoomCompTemplate));
}

ToggleCameraCompTemplate* activeToggleCameraCompTemplate()
{
    return static_cast<ToggleCameraCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponZoomCompTemplate,
                                   CID_ToggleCameraCompTemplate));
}

DefaultSoundCompTemplate* activeDefaultSoundCompTemplate()
{
    return static_cast<DefaultSoundCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponSoundCompTemplate,
                                   CID_DefaultSoundCompTemplate));
}

AnimationCompTemplate* activeAnimationCompTemplate()
{
    return static_cast<AnimationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponAnimationCompTemplate,
                                   CID_AnimationCompTemplate));
}

DefaultAnimationCompTemplate* activeDefaultAnimationCompTemplate()
{
    return static_cast<DefaultAnimationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponAnimationCompTemplate,
                                   CID_DefaultAnimationCompTemplate));
}

WeaponBasedRecoilCompTemplate* activeWeaponBasedRecoilCompTemplate()
{
    return static_cast<WeaponBasedRecoilCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponRecoilCompTemplate,
                                   CID_WeaponBasedRecoilCompTemplate));
}

SoldierBasedRecoilCompTemplate* activeSoldierBasedRecoilCompTemplate()
{
    return static_cast<SoldierBasedRecoilCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponRecoilCompTemplate,
                                   CID_SoldierBasedRecoilCompTemplate));
}

DeviationCompTemplate* activeDeviationCompTemplate()
{
    return static_cast<DeviationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponDeviationCompTemplate,
                                   CID_DeviationCompTemplate));
}

TargetDeviationCompTemplate* activeTargetDeviationCompTemplate()
{
    return static_cast<TargetDeviationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponDeviationCompTemplate,
                                   CID_TargetDeviationCompTemplate));
}

SimpleDeviationCompTemplate* activeSimpleDeviationCompTemplate()
{
    return static_cast<SimpleDeviationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponDeviationCompTemplate,
                                   CID_SimpleDeviationCompTemplate));
}

SoldierDeviationCompTemplate* activeSoldierDeviationCompTemplate()
{
    return static_cast<SoldierDeviationCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponDeviationCompTemplate,
                                   CID_SoldierDeviationCompTemplate));
}

TargetCompTemplate* activeTargetCompTemplate()
{
    return static_cast<TargetCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponTargetCompTemplate,
                                   CID_TargetCompTemplate));
}

MultiFireArmTargetCompTemplate* activeMultiFireArmTargetCompTemplate()
{
    return static_cast<MultiFireArmTargetCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponTargetCompTemplate,
                                   CID_MultiFireArmTargetCompTemplate));
}

LPTargetCompTemplate* activeLPTargetCompTemplate()
{
    return static_cast<LPTargetCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponTargetCompTemplate,
                                   CID_LPTargetCompTemplate));
}

SimpleTargetCompTemplate* activeSimpleTargetCompTemplate()
{
    return static_cast<SimpleTargetCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponTargetCompTemplate,
                                   CID_SimpleTargetCompTemplate));
}

void objTemplDeviationSetFireDev(float maximum, float add, float subtract)
{
    activeDeviationCompTemplate()->setFireDev(maximum, add, subtract);
}

void objTemplFireAddFireRate(int fireRate)
{
    activeFireCompTemplate()->addFireRate(fireRate);
}

void objTemplFireAddTimeEvent(WeaponTrigger trigger, WeaponAction action, float seconds)
{
    activeSingleFireCompTemplate()->addWeaponTimeEvent(trigger, action, seconds);
}

void objTemplZoomAddZoomFactor(float factor)
{
    activeDefaultZoomCompTemplate()->addZoomFactor(factor);
}

void objTemplTargetSetOnLockChangeToWeapon(bool enabled, std::string weaponName)
{
    activeTargetCompTemplate()->setOnLockChangeToWeapon(enabled, weaponName);
}

void objTemplMultiFireAddBarrelName(std::string name)
{
    activeMultiFireCompTemplate()->addBarrelName(name);
}

void objTemplMultiFireRemoveBarrelName(std::string name)
{
    activeMultiFireCompTemplate()->removeBarrelName(name);
}

bool objTemplMultiFireIsBarrel(std::string name)
{
    return activeMultiFireCompTemplate()->isBarrel(name);
}

void objTemplSoldierDeviationSetTurnDev(float maximum, float pitch, float yaw, float subtract)
{
    activeSoldierDeviationCompTemplate()->setTurnDev(maximum, pitch, yaw, subtract);
}

void objTemplSoldierDeviationSetSpeedDev(float maximum, float forward, float strafe, float subtract)
{
    activeSoldierDeviationCompTemplate()->setSpeedDev(maximum, forward, strafe, subtract);
}

void objTemplSoldierDeviationSetMiscDev(float maximum, float jump, float subtract)
{
    activeSoldierDeviationCompTemplate()->setMiscDev(maximum, jump, subtract);
}

// The SET arm, as the retail exec has it: assign the authored name, null the resolved cache.
void objTemplProjectileTemplateSet(const std::string& templateName)
{
    GenericFireArmTemplate* const fireArm = activeFireArm();
    fireArm->m_projectileTemplateName = templateName;
    fireArm->m_projectileTemplate = 0;
}

// ConsoleClass324, 0x85C3E80 - the exact mirror of the primary above, on +476/+484.
void objTemplSecondaryProjectileTemplateSet(const std::string& templateName)
{
    GenericFireArmTemplate* const fireArm = activeFireArm();
    fireArm->m_secondaryProjectileTemplateName = templateName;
    fireArm->m_secondaryProjectileTemplate = 0;
}

// the ten raw-field SET arms
// Each generated executor stores straight into the field off getActiveTemplate(...) with no setter
// symbol in between; the offset each one writes is in the comment. See GenericFireArmTemplate.h's
// public-island block for the whole table.
void objTemplVelocitySet(float v)               { activeFireArm()->m_velocity = v; }               // +456
void objTemplKeepProjectilesSet(float v)        { activeFireArm()->m_keepProjectiles = v; }        // +488
void objTemplHeatAddWhenFireSet(float v)        { activeFireArm()->m_heatAddWhenFire = v; }        // +432
void objTemplCoolDownPerSecSet(float v)         { activeFireArm()->m_coolDownPerSec = v; }         // +436
void objTemplInheritHeatFromPrimarySet(bool v)  { activeFireArm()->m_inheritHeatFromPrimary = v; } // +444
void objTemplIsSelectableSet(bool v)            { activeFireArm()->m_isSelectable = v; }           // +492
void objTemplForceSustainedFireSet(bool v)      { activeFireArm()->m_canInternalHandleMessage = v; } // +493
void objTemplHideFirstPersonSet(bool v)         { activeFireArm()->m_setHideFirstPerson = v; }     // +424
void objTemplBlockInputOnRotBundleSet(const std::string& v)
                                                { activeFireArm()->m_blockInputOnRotBundle = v; }  // +500

// the two that route through a real method
void objTemplDelayToUseSet(float v)      { activeFireArm()->setDelayToUse(v); }        // also caches x30
void objTemplOverheatPenaltySet(float v) { activeFireArm()->setOverheatPenalty(v); }   // clamped at 10

} // namespace

// The retail defaults for this property block: ("ObjectTemplate", access 2, category 0x10).
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 16)

// ELF 0x85C1E50 dispatches ItemTemplate's primary +0x148/+0x14C; BF2.exe 0x50D18F
// and dedicated PE 0x4886D0 use IItemTemplate +0x18/+0x1C after the +0x22C adjustment.
// This registration is independent of GenericFireArmTemplate's later itemType binding.
BF2_CONSOLE_PROPERTY(itemType, int, activeItemTemplate(),
                     setItemType, getItemType, kWeaponConsoleTag)

// BF2.exe 0x50D2AE: the obsolete Item yaw property only selects the template.
namespace {
float objectTemplateGetYawSpeed()
{
    getActiveTemplate(CID_ItemTemplate);
    return 0.0f;
}
void objectTemplateSetYawSpeed(float)
{
    getActiveTemplate(CID_ItemTemplate);
}
}
BF2_CONSOLE_PROPERTY_FN(yawSpeed, float, getActiveTemplate(CID_ItemTemplate) != 0,
                        objectTemplateGetYawSpeed(), objectTemplateSetYawSpeed, kWeaponConsoleTag)

// GenericFireArmTemplate's item identity properties. The generated executors are attested in the
// PE at 0x489AF0 (itemIndex) and the adjacent itemType class; the ELF accessors are
// ..0x8256D40. These are load-bearing for Kit::init: without itemIndex registration every
// firearm retains -1, so the retail duplicate-index assertion sees the second weapon as a duplicate.
BF2_CONSOLE_PROPERTY(itemIndex, int, activeFireArmItemTemplate(),
                     setItemIndex, getItemIndex, kWeaponConsoleTag)

BF2_CONSOLE_PROPERTY(itemType, int, activeFireArmItemTemplate(),
                     setItemType, getItemType, kWeaponConsoleTag)

// ELF 0x085C3900/0x085C3E80 snapshot the string before selecting the firearm.
// BF2.exe 0x0050D814/0x0050D98A and dedicated PE 0x00489100/0x00489320 agree.
BF2_CONSOLE_PROPERTY_FN_VALUE(projectileTemplate, std::string,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_projectileTemplateName,
                        objTemplProjectileTemplateSet, kWeaponConsoleTag)

// Firearm template properties. delayToUse and overheatPenalty call setters with side effects;
// the remaining rows directly update their authored values.
BF2_CONSOLE_PROPERTY_FN(velocity, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_velocity,
                        objTemplVelocitySet, kWeaponConsoleTag)

BF2_CONSOLE_PROPERTY_FN_VALUE(secondaryProjectileTemplate, std::string,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_secondaryProjectileTemplateName,
                        objTemplSecondaryProjectileTemplateSet, kWeaponConsoleTag)

BF2_CONSOLE_PROPERTY_FN(keepProjectiles, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_keepProjectiles,
                        objTemplKeepProjectilesSet, kWeaponConsoleTag)

// The GET arm reads the float at +412 directly; only the SET arm goes through the method that
// also refreshes the +416 tick cache. That asymmetry is the executor's, not ours.
BF2_CONSOLE_PROPERTY_FN(delayToUse, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_delayToUse,
                        objTemplDelayToUseSet, kWeaponConsoleTag)

// the overheat model. All four were dead, which is why GenericFireArm::postFire's heat
// arithmetic has never had an effect: heatAddWhenFire stayed 0.0f on every weapon.
BF2_CONSOLE_PROPERTY_FN(heatAddWhenFire, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_heatAddWhenFire,
                        objTemplHeatAddWhenFireSet, kWeaponConsoleTag)

BF2_CONSOLE_PROPERTY_FN(coolDownPerSec, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_coolDownPerSec,
                        objTemplCoolDownPerSecSet, kWeaponConsoleTag)

// Same GET/SET asymmetry as delayToUse: the read is the raw field, the write is clamped at 10.
BF2_CONSOLE_PROPERTY_FN(overheatPenalty, float,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_overheatPenalty,
                        objTemplOverheatPenaltySet, kWeaponConsoleTag)

BF2_CONSOLE_PROPERTY_FN(inheritHeatFromPrimary, bool,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_inheritHeatFromPrimary,
                        objTemplInheritHeatFromPrimarySet, kWeaponConsoleTag)

BF2_CONSOLE_PROPERTY_FN(isSelectable, bool,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_isSelectable,
                        objTemplIsSelectableSet, kWeaponConsoleTag)

// The .con spelling and the member name differ - see the header's note on this field.
BF2_CONSOLE_PROPERTY_FN(forceSustainedFire, bool,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_canInternalHandleMessage,
                        objTemplForceSustainedFireSet, kWeaponConsoleTag)

// registered AS `hideFirstPerson`, which is the bare property string at 0x88FEE16 - NOT the
// `setHideFirstPerson` spelling makeScript writes. Registering the parser's name is what makes a
// .con file load; retail's save side emits a line its own parser rejects. No stock file writes it.
BF2_CONSOLE_PROPERTY_FN(hideFirstPerson, bool,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_setHideFirstPerson,
                        objTemplHideFirstPersonSet, kWeaponConsoleTag)

// ELF 0x085C7DC0 / BF2.exe 0x0050E948 / dedicated PE 0x0048ABD0:
// own the input string before selecting the firearm.
BF2_CONSOLE_PROPERTY_FN_VALUE(blockInputOnRotBundle, std::string,
                        getActiveTemplate(CID_GenericFireArmTemplate) != 0,
                        activeFireArm()->m_blockInputOnRotBundle,
                        objTemplBlockInputOnRotBundleSet, kWeaponConsoleTag)

// Common fire-component template surface.  The PE generated executors are 0x48BA40..0x48D040;
// all gate through getActiveTemplateComponent(50417, 38100).  `addFireRate` is exactly an `int`
// method argument in the generated constructor (0x48C7E0), not an unresolved FireRate parser.
BF2_CONSOLE_PROPERTY(fire.roundsPerMinute, int, activeFireCompTemplate(),
                     setRoundsPerMinute, getRoundsPerMinute, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.fireStartDelay, RandomDistribution, activeFireCompTemplate(),
                     setFireStartDelay, getFireStartDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.fireLaunchDelay, float, activeFireCompTemplate(),
                     setFireLaunchDelay, getFireLaunchDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(fire.fireInput, io::PlayerInputMap,
    activeFireCompTemplate(), setFireInput, getFireInput, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(fire.altFireInput, io::PlayerInputMap,
    activeFireCompTemplate(), setAltFireInput, getAltFireInput, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(fire.ignoreFireButton, io::PlayerInputMap,
    activeFireCompTemplate(), setIgnoreFireButton, getIgnoreFireButton, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.batchSize, int, activeFireCompTemplate(),
                     setBatchSize, getBatchSize, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.burstSize, int, activeFireCompTemplate(),
                     setBurstSize, getBurstSize, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(fire.addFireRate, objTemplFireAddFireRate,
                            activeFireCompTemplate() != 0, int, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.projectileStartPosition, Vec3, activeFireCompTemplate(),
                     setProjectileStartPosition, getProjectileStartPosition, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.fireInCameraDof, bool, activeFireCompTemplate(),
                     setFireInCameraDof, getFireInCameraDof, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.fireInCameraDofLocked, bool, activeFireCompTemplate(),
                     setFireInCameraDofLocked, getFireInCameraDofLocked, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.maxProjectilesInWorld, int, activeFireCompTemplate(),
                     setMaxProjectilesInWorld, getMaxProjectilesInWorld, kWeaponConsoleTag)

// `fire.addTimeEvent` is the one recovered three-argument active method in this slice.  Spell the
// local generated class out because the shared macro family currently has active forms only up to
// arity two.  Constructor metadata and executor are PE 0x48D0A0 / 0x48D230; the type spellings are
// exactly WeaponTrigger, WeaponAction, float and the active concrete CID is 38107.
#define BF2_WEAPON_METHOD_3_ACTIVE(fnName, target, activeExpr, A0, A1, A2, listTag)                \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                     \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 3, 3, "void", false)                                                   \
        m_argTypes[0] = #A0;                                                                       \
        m_argTypes[1] = #A1;                                                                       \
        m_argTypes[2] = #A2;                                                                       \
    BF2_CC_TAIL(3, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 3) return;                                                               \
        m_hasReturnValue = false;                                                                  \
        target(BF2_CC_ARG(A0, 0), BF2_CC_ARG(A1, 1), BF2_CC_ARG(A2, 2));                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                            \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
        BF2_CC_CONVERT(A1, 2)                                                                      \
        BF2_CC_CONVERT(A2, 3)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                               \
}

BF2_WEAPON_METHOD_3_ACTIVE(fire.addTimeEvent, objTemplFireAddTimeEvent,
                           activeSingleFireCompTemplate() != 0,
                           WeaponTrigger, WeaponAction, float, kWeaponConsoleTag)

#undef BF2_WEAPON_METHOD_3_ACTIVE

// SingleFireCompTemplate surface.  These bindings all gate CID 38107 in the PE executors
// (0x48D4B0..0x48E2B0); the five delay properties call the named time-event wrappers while the
// four scalar properties directly address the recovered leaf fields.
BF2_CONSOLE_PROPERTY(fire.hideWeaponAfterFiringDelay, float, activeSingleFireCompTemplate(),
                     setHideWeaponAfterFiringDelay, getHideWeaponAfterFiringDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.dropWeaponAfterFiringDelay, float, activeSingleFireCompTemplate(),
                     setDropWeaponAfterFiringDelay, getDropWeaponAfterFiringDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.showWeaponAfterReloadDelay, float, activeSingleFireCompTemplate(),
                     setShowWeaponAfterReloadDelay, getShowWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.dropWeaponAfterReloadDelay, float, activeSingleFireCompTemplate(),
                     setDropWeaponAfterReloadDelay, getDropWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.hideWeaponAfterReloadDelay, float, activeSingleFireCompTemplate(),
                     setHideWeaponAfterReloadDelay, getHideWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.dropLod, int, activeSingleFireCompTemplate(),
                     setDropLod, getDropLod, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.hideLod, int, activeSingleFireCompTemplate(),
                     setHideLod, getHideLod, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.busyUntilButtonRelease, bool, activeSingleFireCompTemplate(),
                     setBusyUntilButtonRelease, getBusyUntilButtonRelease, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.onlyFireWhenProne, bool, activeSingleFireCompTemplate(),
                     setOnlyFireWhenProne, getOnlyFireWhenProne, kWeaponConsoleTag)

// MultiFireCompTemplate and LPFireCompTemplate.  The first three entries are genuine methods:
// add/remove mutate the authored barrel-name list and isBarrel returns a bool.  `radioMessageDelay`
// belongs to LPFire, despite sitting beside MultiFire's registrations in the retail weapons TU.
BF2_CONSOLE_METHOD_1_ACTIVE(fire.addBarrelName, objTemplMultiFireAddBarrelName,
                            activeMultiFireCompTemplate() != 0,
                            std::string, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(fire.removeBarrelName, objTemplMultiFireRemoveBarrelName,
                            activeMultiFireCompTemplate() != 0,
                            std::string, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(fire.isBarrel, objTemplMultiFireIsBarrel, bool,
                                activeMultiFireCompTemplate() != 0,
                                std::string, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.useDummyProjectiles, bool, activeMultiFireCompTemplate(),
                     setUseDummyProjectiles, getUseDummyProjectiles, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.radioMessageDelay, float, activeLPFireCompTemplate(),
                     setRadioMessageDelay, getRadioMessageDelay, kWeaponConsoleTag)

// ThrownFireCompTemplate.  The property constructors at PE 0x48EC60..0x48F600 spell all scalar
// arguments `float`, except the exact `Vec3` spelling for projectileStartRotation.  Their
// executors gate CID 38110.  In particular, projectileStartRotation writes the leaf's own Vec3 at
// PE +0xA0; it is not a guessed alias of FireCompTemplate's earlier rotation member.
BF2_CONSOLE_PROPERTY(fire.fireLaunchDelaySoft, float, activeThrownFireCompTemplate(),
                     setFireLaunchDelaySoft, getFireLaunchDelaySoft, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.timeToReachMaxStrengthSlow, float, activeThrownFireCompTemplate(),
                     setTimeToReachMaxStrengthSlow, getTimeToReachMaxStrengthSlow,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.pullbackTime, float, activeThrownFireCompTemplate(),
                     setPullbackTime, getPullbackTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.showWeaponAfterReloadDelay, float, activeThrownFireCompTemplate(),
                     setShowWeaponAfterReloadDelay, getShowWeaponAfterReloadDelay,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.projectileStartRotation, Vec3, activeThrownFireCompTemplate(),
                     setProjectileStartRotation, getProjectileStartRotation, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.randomRotationSpeed, float, activeThrownFireCompTemplate(),
                     setRandomRotationSpeed, getRandomRotationSpeed, kWeaponConsoleTag)

// ExplosivesFireCompTemplate. PE constructors 0x48F7C0/0x48F9A0/0x48FB70/0x48FDC0 in .CRT
// declaration order and their
// generated executors gate CID 38111; detonatorObject is the recovered direct std::string field
// binding while the three times use their cache-updating named setters.
BF2_CONSOLE_PROPERTY(fire.toggleWeaponTime, float, activeExplosivesFireCompTemplate(),
                     setToggleWeaponTime, getToggleWeaponTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.triggerChargesTime, float, activeExplosivesFireCompTemplate(),
                     setTriggerChargesTime, getTriggerChargesTime, kWeaponConsoleTag)
namespace {
// These three executors make a second argument copy and a value-returning GET.
// [PLATFORM] ELF 0x085D5050/0x085D88A0/0x085F0200 copy after selection;
// PE copies first (client 0x00511DFD/0x00512BF9/0x00518DB5,
// dedicated 0x0048FC60/0x004911A0/0x0049A570).
template<class Receiver>
void copyConsoleString(Receiver* (*select)(),
                       void (Receiver::*setter)(const std::string&), const std::string& input)
{
#if !DEDICATED || defined(_WIN32)
    const std::string value = input;
    Receiver* receiver = select();
#else
    Receiver* receiver = select();
    const std::string value = input;
#endif
    (receiver->*setter)(value);
}
std::string detonatorObjectGet() { return activeExplosivesFireCompTemplate()->getDetonatorObject(); }
void detonatorObjectSet(const std::string& value)
{ copyConsoleString(activeExplosivesFireCompTemplate, &ExplosivesFireCompTemplate::setDetonatorObject, value); }
std::string magLinkWeaponGet() { return activeAmmoCompTemplate()->getMagLinkWeapon(); }
void magLinkWeaponSet(const std::string& value)
{ copyConsoleString(activeAmmoCompTemplate, &AmmoCompTemplate::setMagLinkWeapon, value); }
std::string connectionEffectGet() { return activeTargetCompTemplate()->getConnectionEffect(); }
void connectionEffectSet(const std::string& value)
{ copyConsoleString(activeTargetCompTemplate, &TargetCompTemplate::setConnectionEffect, value); }
}
BF2_CONSOLE_PROPERTY_FN_VALUE(fire.detonatorObject, std::string, activeExplosivesFireCompTemplate() != 0,
                             detonatorObjectGet(), detonatorObjectSet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(fire.showWeaponAfterReloadDelay, float, activeExplosivesFireCompTemplate(),
                     setShowWeaponAfterReloadDelay, getShowWeaponAfterReloadDelay,
                     kWeaponConsoleTag)

// AmmoCompTemplate's fourteen common properties.  The generated executors gate the abstract base
// implementation CID so both concrete ammo leaves inherit this surface.  Duration/fraction fields
// use the recovered setters: they preserve the clamped `changeMagAt` and the truncated 30 Hz caches.
BF2_CONSOLE_PROPERTY(ammo.autoReload, bool, activeAmmoCompTemplate(),
                     setAutoReload, getAutoReload, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.instantReloadOnEnable, bool, activeAmmoCompTemplate(),
                     setInstantReloadOnEnable, getInstantReloadOnEnable, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.ammoType, int, activeAmmoCompTemplate(),
                     setAmmoType, getAmmoType, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.magSize, int, activeAmmoCompTemplate(),
                     setMagSize, getMagSize, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.nrOfMags, int, activeAmmoCompTemplate(),
                     setNrOfMags, getNrOfMags, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.reloadAmount, int, activeAmmoCompTemplate(),
                     setReloadAmount, getReloadAmount, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.reloadTime, float, activeAmmoCompTemplate(),
                     setReloadTime, getReloadTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.firstShotExtraTime, float, activeAmmoCompTemplate(),
                     setExtraReloadTimeFirst, getFirstShotExtraTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.lastShotExtraTime, float, activeAmmoCompTemplate(),
                     setExtraReloadTimeLast, getLastShotExtraTime, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.changeMagAt, float, activeAmmoCompTemplate(),
                     setChangeMagAt, getChangeMagAt, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(ammo.magLinkWeapon, std::string, activeAmmoCompTemplate() != 0,
                             magLinkWeaponGet(), magLinkWeaponSet, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.minimumTimeUntilReload, float, activeAmmoCompTemplate(),
                     setMinimumTimeToReload, getMinimumTimeUntilReload, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.toggleWhenNoAmmo, bool, activeAmmoCompTemplate(),
                     setToggleWhenNoAmmo, getToggleWhenNoAmmo, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.reloadWithoutPlayer, bool, activeAmmoCompTemplate(),
                     setReloadWithoutPlayer, getReloadWithoutPlayer, kWeaponConsoleTag)

// ReplenishingAmmoCompTemplate's seven leaf properties.  abilityDrain/abilityStrength use their
// cache-updating setters; replenishingType is the recovered RTHeal/RTAmmo enum parser above.
BF2_CONSOLE_PROPERTY(ammo.abilityDrain, float, activeReplenishingAmmoCompTemplate(),
                     setAbilityDrain, getAbilityDrain, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.abilityCost, float, activeReplenishingAmmoCompTemplate(),
                     setAbilityCost, getAbilityCost, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.abilityMaterial, int, activeReplenishingAmmoCompTemplate(),
                     setAbilityMaterial, getAbilityMaterial, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.abilityRadius, float, activeReplenishingAmmoCompTemplate(),
                     setAbilityRadius, getAbilityRadius, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.abilityStrength, float, activeReplenishingAmmoCompTemplate(),
                     setAbilityStrength, getAbilityStrength, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(ammo.replenishingType, ReplenishingType,
    activeReplenishingAmmoCompTemplate(), setReplenishingType, getReplenishingType, 0, 2, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(ammo.onlyActiveWhileFiring, bool, activeReplenishingAmmoCompTemplate(),
                     setOnlyActiveWhileFiring, getOnlyActiveWhileFiring, kWeaponConsoleTag)

// Common deviation surface. The generated executors resolve the base implementation through
// IID 50428/CID 38102, so all three leaves inherit it. Registration order is the PE's .CRT order;
// each grouped method preserves retail's non-obvious `maximum`-first argument order.
BF2_CONSOLE_METHOD_3(deviation.setFireDev, objTemplDeviationSetFireDev,
                     activeDeviationCompTemplate() != 0,
                     float, float, float, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.minDev, float, activeDeviationCompTemplate(),
                     setMinDev, getMinDev, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.subProjectileDev, float, activeDeviationCompTemplate(),
                     setSubProjectileDev, getSubProjectileDev, kWeaponConsoleTag)
// ELF ConsoleClass441, executor 0x085DCCD0: IID_IWeaponDeviationCompTemplate,
// CID_SimpleDeviationCompTemplate; direct maximum field at +0x10.
BF2_CONSOLE_PROPERTY(deviation.fireDevMax, float, activeSimpleDeviationCompTemplate(),
                     setFireDevMax, getFireDevMax, kWeaponConsoleTag)
// ELF ConsoleClass442, executor 0x085DD150: SimpleDeviationCompTemplate +0x08.
BF2_CONSOLE_PROPERTY(deviation.fireDevAdd, float, activeSimpleDeviationCompTemplate(),
                     setFireDevAdd, getFireDevAdd, kWeaponConsoleTag)
// ELF ConsoleClass443, executor 0x085DD5D0: SimpleDeviationCompTemplate +0x0C.
BF2_CONSOLE_PROPERTY(deviation.fireDevSub, float, activeSimpleDeviationCompTemplate(),
                     setFireDevSub, getFireDevSub, kWeaponConsoleTag)

// TargetDeviation's one leaf field. Retail gates it through the same deviation IID and concrete
// CID 38126, then addresses the template's +0x20 radius.
BF2_CONSOLE_PROPERTY(deviation.radius, float, activeTargetDeviationCompTemplate(),
                     setRadius, getRadius, kWeaponConsoleTag)

// SoldierDeviationCompTemplate. The four-argument setters store maximum last in memory (at the
// highest field offset); the three-argument misc setter follows the same maximum-first contract.
BF2_CONSOLE_METHOD_4(deviation.setTurnDev, objTemplSoldierDeviationSetTurnDev,
                     activeSoldierDeviationCompTemplate() != 0,
                     float, float, float, float, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_4(deviation.setSpeedDev, objTemplSoldierDeviationSetSpeedDev,
                     activeSoldierDeviationCompTemplate() != 0,
                     float, float, float, float, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_3(deviation.setMiscDev, objTemplSoldierDeviationSetMiscDev,
                     activeSoldierDeviationCompTemplate() != 0,
                     float, float, float, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.turnDevAddPitch, float, activeSoldierDeviationCompTemplate(),
                     setTurnDevAddPitch, getTurnDevAddPitch, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.turnDevAddYaw, float, activeSoldierDeviationCompTemplate(),
                     setTurnDevAddYaw, getTurnDevAddYaw, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.turnDevSub, float, activeSoldierDeviationCompTemplate(),
                     setTurnDevSub, getTurnDevSub, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.turnDevMax, float, activeSoldierDeviationCompTemplate(),
                     setTurnDevMax, getTurnDevMax, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.speedDevAddForward, float, activeSoldierDeviationCompTemplate(),
                     setSpeedDevAddForward, getSpeedDevAddForward, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.speedDevAddStrafe, float, activeSoldierDeviationCompTemplate(),
                     setSpeedDevAddStrafe, getSpeedDevAddStrafe, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.speedDevSub, float, activeSoldierDeviationCompTemplate(),
                     setSpeedDevSub, getSpeedDevSub, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.speedDevMax, float, activeSoldierDeviationCompTemplate(),
                     setSpeedDevMax, getSpeedDevMax, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.miscDevAddJump, float, activeSoldierDeviationCompTemplate(),
                     setMiscDevAddJump, getMiscDevAddJump, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.miscDevSub, float, activeSoldierDeviationCompTemplate(),
                     setMiscDevSub, getMiscDevSub, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.miscDevMax, float, activeSoldierDeviationCompTemplate(),
                     setMiscDevMax, getMiscDevMax, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.devModStand, float, activeSoldierDeviationCompTemplate(),
                     setDevModStand, getDevModStand, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.devModCrouch, float, activeSoldierDeviationCompTemplate(),
                     setDevModCrouch, getDevModCrouch, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.devModLie, float, activeSoldierDeviationCompTemplate(),
                     setDevModLie, getDevModLie, kWeaponConsoleTag)
// [PLATFORM] Win32 registers devModZoom. The Linux ELF's corresponding string is the shorter
// deviation.devMod; this dedicated-server rebuild follows the PE console ABI.
BF2_CONSOLE_PROPERTY(deviation.devModZoom, float, activeSoldierDeviationCompTemplate(),
                     setDevModZoom, getDevModZoom, kWeaponConsoleTag)
// ELF ConsoleClass467..469, executors 0x085E3790/0x085E3C10/0x085E4090:
// the soldier receiver has separate registrations for the inherited +0x08/+0x0C/+0x10 fields.
BF2_CONSOLE_PROPERTY(deviation.fireDevAdd, float, activeSoldierDeviationCompTemplate(),
                     setFireDevAdd, getFireDevAdd, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.fireDevSub, float, activeSoldierDeviationCompTemplate(),
                     setFireDevSub, getFireDevSub, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(deviation.fireDevMax, float, activeSoldierDeviationCompTemplate(),
                     setFireDevMax, getFireDevMax, kWeaponConsoleTag)

// DefaultZoomCompTemplate.  PE generated executors gate the base two properties through
// IID 50440/CID 38104 and the seven leaf properties through IID 50440/CID 38117.
// The spelling mismatch is shipped: the standalone command registered here is `zoomInput`, while
// ZoomCompTemplate::makeScript emits `cameraInput`. Preserve both rather than normalising them.
BF2_CONSOLE_PROPERTY_RANGED(zoom.zoomInput, io::PlayerInputMap,
    activeZoomCompTemplate(), setCameraInput, getCameraInput, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.onlyZoomWhenProne, bool, activeZoomCompTemplate(),
                     setOnlyZoomWhenProne, getOnlyZoomWhenProne, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(zoom.addZoomFactor, objTemplZoomAddZoomFactor,
                            activeDefaultZoomCompTemplate() != 0, float, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.zoomDelay, float, activeDefaultZoomCompTemplate(),
                     setZoomDelay, getZoomDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.zoomLod, int, activeDefaultZoomCompTemplate(),
                     setZoomLod, getZoomLod, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.changeFovDelay, float, activeDefaultZoomCompTemplate(),
                     setChangeFovDelay, getChangeFovDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.zoomOutAfterFire, bool, activeDefaultZoomCompTemplate(),
                     setZoomOutAfterFire, getZoomOutAfterFire, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.mouseSpeedMod, float, activeDefaultZoomCompTemplate(),
                     setMouseSpeedMod, getMouseSpeedMod, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.disableMuzzleWhenZoomed, bool, activeDefaultZoomCompTemplate(),
                     setDisableMuzzleWhenZoomed, getDisableMuzzleWhenZoomed, kWeaponConsoleTag)

// ToggleCameraCompTemplate's six camera-switch properties (IID 50440/CID 38118).
// BF2.exe 0x51688F/0x516C28 binds the two view modes with CameraViewMode metadata.
namespace {
CameraViewMode getChangeViewMode() { return static_cast<CameraViewMode>(activeToggleCameraCompTemplate()->getChangeCameraViewMode()); }
void setChangeViewMode(CameraViewMode value) { activeToggleCameraCompTemplate()->setChangeCameraViewMode(value); }
CameraViewMode getStartViewMode() { return static_cast<CameraViewMode>(activeToggleCameraCompTemplate()->getStartCameraViewMode()); }
void setStartViewMode(CameraViewMode value) { activeToggleCameraCompTemplate()->setStartCameraViewMode(value); }
}
BF2_CONSOLE_PROPERTY(zoom.changeCameraId, int, activeToggleCameraCompTemplate(),
                     setChangeCameraId, getChangeCameraId, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(zoom.changeCameraViewMode, CameraViewMode, activeToggleCameraCompTemplate() != 0,
                               getChangeViewMode(), setChangeViewMode, 0, 8, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.startCameraId, int, activeToggleCameraCompTemplate(),
                     setStartCameraId, getStartCameraId, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(zoom.startCameraViewMode, CameraViewMode, activeToggleCameraCompTemplate() != 0,
                               getStartViewMode(), setStartViewMode, 0, 8, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.useProjectileCamera, bool, activeToggleCameraCompTemplate(),
                     setUseProjectileCamera, getUseProjectileCamera, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(zoom.allowUntoggledFire, bool, activeToggleCameraCompTemplate(),
                     setAllowUntoggledFire, getAllowUntoggledFire, kWeaponConsoleTag)

// SoldierBasedRecoilCompTemplate's eight properties come first in the retail registration order.
// The following six WeaponBased properties resolve the same recoil-template secondary identity
// (IID 50424), then require their respective concrete CID. Cache-updating setters retain the
// derived periods and recoil graph consumed by the runtimes.
BF2_CONSOLE_PROPERTY(recoil.hasRecoilForce, bool, activeSoldierBasedRecoilCompTemplate(),
                     setHasRecoilForce, getHasRecoilForce, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.goBackOnRecoil, bool, activeSoldierBasedRecoilCompTemplate(),
                     setGoBackOnRecoil, getGoBackOnRecoil, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilForceUp, RandomDistribution,
                     activeSoldierBasedRecoilCompTemplate(),
                     setRecoilForceUp, getRecoilForceUp, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilForceLeftRight, RandomDistribution,
                     activeSoldierBasedRecoilCompTemplate(),
                     setRecoilForceLeftRight, getRecoilForceLeftRight, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.zoomModifier, float, activeSoldierBasedRecoilCompTemplate(),
                     setZoomModifier, getZoomModifier, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilGraphFrameCount, int,
                     activeSoldierBasedRecoilCompTemplate(),
                     setRecoilGraphNumFrames, getRecoilGraphFrameCount, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_FLOAT(recoil.recoilGraphExponent, float,
    activeSoldierBasedRecoilCompTemplate() != 0, activeSoldierBasedRecoilCompTemplate()->getRecoilGraphExponent(), activeSoldierBasedRecoilCompTemplate()->setRecoilGraphExponent, 0.0f, 10.0f, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilGraphTotalMovement, float,
                     activeSoldierBasedRecoilCompTemplate(),
                     setRecoilGraphTotalMove, getRecoilGraphTotalMovement, kWeaponConsoleTag)

BF2_CONSOLE_PROPERTY(recoil.recoilSize, float, activeWeaponBasedRecoilCompTemplate(),
                     setRecoilSize, getRecoilSize, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilSpeed, float, activeWeaponBasedRecoilCompTemplate(),
                     setRecoilSpeed, getRecoilSpeed, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilSpeedGB, float, activeWeaponBasedRecoilCompTemplate(),
                     setRecoilSpeedGB, getRecoilSpeedGB, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.recoilForce, float, activeWeaponBasedRecoilCompTemplate(),
                     setRecoilForce, getRecoilForce, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.cameraRecoilSpeed, float, activeWeaponBasedRecoilCompTemplate(),
                     setCameraRecoilSpeed, getCameraRecoilSpeed, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(recoil.cameraRecoilSize, float, activeWeaponBasedRecoilCompTemplate(),
                     setCameraRecoilSize, getCameraRecoilSize, kWeaponConsoleTag)

// ELF ConsoleClass517, executor 0x085ED250 and gate 0x085ECFC0: IID 50436/CID 38120,
// DefaultAnimationCompTemplate, calling the inherited animate-on-zoom virtual pair.
// BF2.exe executor 0x00518266/gate 0x0051859E loads the same CID from 0x0091C2A4.
BF2_CONSOLE_PROPERTY(animation.animateOnZoom, bool, activeDefaultAnimationCompTemplate(),
                     setAnimateOnZoom, getAnimateOnZoom, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(animation.useShiftAnimation, bool, activeDefaultAnimationCompTemplate(),
                     setUseShiftAnimation, getUseShiftAnimation, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(animation.shiftDelay, float, activeDefaultAnimationCompTemplate(),
                     setShiftDelay, getShiftDelay, kWeaponConsoleTag)
// A float command over the bool accessor pair: ELF 0x85EE020 / BF2.exe 0x518603 pass value != 0
// (unordered counts as true) to setLoopingFire (ELF vslot +0x44) and answer getLoopingFire() as 0 or 1.
namespace {
float weaponGetLoopingFire() { return static_cast<float>(activeDefaultAnimationCompTemplate()->getLoopingFire()); }
void weaponSetLoopingFire(float value) { activeDefaultAnimationCompTemplate()->setLoopingFire(value != 0.0f); }
}
BF2_CONSOLE_PROPERTY_FN(animation.loopingFire, float, activeDefaultAnimationCompTemplate() != 0,
                        weaponGetLoopingFire(), weaponSetLoopingFire, kWeaponConsoleTag)

// Target component family in retail registration order. The base PE executors resolve
// IID 50444/CID 38106; the three leaf groups require their concrete CIDs. The two-argument
// onLockChangeToWeapon command is the shipped bool/string method rather than a scalar property.
BF2_CONSOLE_PROPERTY_RANGED(target.targetInput, io::PlayerInputMap,
    activeTargetCompTemplate(), setTargetInput, getTargetInput, 0, 64, kWeaponConsoleTag)
BF2_CONSOLE_METHOD_2_ACTIVE(target.onLockChangeToWeapon,
                            objTemplTargetSetOnLockChangeToWeapon,
                            activeTargetCompTemplate() != 0,
                            bool, std::string, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_RANGED(target.targetSystem, TargetSystem,
    activeTargetCompTemplate(), setTargetSystem, getTargetSystem, 0, 6, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.maxDistance, float, activeTargetCompTemplate(),
                     setMaxDistance, getMaxDistance, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.setTargetAtMaxDistance, bool, activeTargetCompTemplate(),
                     setSetTargetAtMaxDistance, getSetTargetAtMaxDistance, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(target.connectionEffect, std::string, activeTargetCompTemplate() != 0,
                             connectionEffectGet(), connectionEffectSet, kWeaponConsoleTag)
// These SET arms enable their flag even for false. Discard the macro argument before
// evaluation: the original executors do not read the parsed Boolean slot at all.
// ELF 0x85F0740 / BF2.exe 0x518F96 / dedicated PE 0x49A810.
#define BF2_TARGET_ENABLE_ZOOMED(ignored) activeTargetCompTemplate()->setConnectionEffectOnlyWhenZoomed(true)
BF2_CONSOLE_PROPERTY_FN(target.connectionEffectOnlyWhenZoomed, bool, activeTargetCompTemplate() != 0,
    activeTargetCompTemplate()->getConnectionEffectOnlyWhenZoomed(), BF2_TARGET_ENABLE_ZOOMED, kWeaponConsoleTag)
#undef BF2_TARGET_ENABLE_ZOOMED
// ELF 0x85F0BC0 / BF2.exe 0x5190AA / dedicated PE 0x49A9C0.
#define BF2_TARGET_ENABLE_CAMERA_DIRECTION(ignored) activeTargetCompTemplate()->setUseCameraDirectionToTarget(true)
BF2_CONSOLE_PROPERTY_FN(target.useCameraDirectionToTarget, bool, activeTargetCompTemplate() != 0,
    activeTargetCompTemplate()->getUseCameraDirectionToTarget(), BF2_TARGET_ENABLE_CAMERA_DIRECTION, kWeaponConsoleTag)
#undef BF2_TARGET_ENABLE_CAMERA_DIRECTION
// ELF 0x85F1040 / BF2.exe 0x5191BE / dedicated PE 0x49AB90.
#define BF2_TARGET_ENABLE_LOCK_WARNING(ignored) activeTargetCompTemplate()->setSendVehicleLockWarning(true)
BF2_CONSOLE_PROPERTY_FN(target.sendVehicleLockWarning, bool, activeTargetCompTemplate() != 0,
    activeTargetCompTemplate()->getSendVehicleLockWarning(), BF2_TARGET_ENABLE_LOCK_WARNING, kWeaponConsoleTag)
#undef BF2_TARGET_ENABLE_LOCK_WARNING

BF2_CONSOLE_PROPERTY(target.lockDelay, float, activeMultiFireArmTargetCompTemplate(),
                     setLockDelay, getLockDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.loseLockDelay, float, activeMultiFireArmTargetCompTemplate(),
                     setLoseLockDelay, getLoseLockDelay, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.lockAngle, float, activeMultiFireArmTargetCompTemplate(),
                     setLockAngle, getLockAngle, kWeaponConsoleTag)

// ELF 0x085F2320 / BF2.exe 0x00519618 / dedicated PE 0x0049B260:
// snapshot first; assign the name, then clear the cached template.
BF2_CONSOLE_PROPERTY_FN_VALUE(target.targetObjectTemplate, std::string, activeLPTargetCompTemplate() != 0,
    activeLPTargetCompTemplate()->getTargetObjectTemplateName(),
    activeLPTargetCompTemplate()->setTargetObjectTemplate, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.updateInterval, float, activeLPTargetCompTemplate(),
                     setUpdateInterval, getUpdateInterval, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.disableFireWhenActiveMissile, bool, activeLPTargetCompTemplate(),
                     setDisableFireWhenActiveMissile, getDisableFireWhenActiveMissile,
                     kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.disableGuidanceOnReload, bool, activeLPTargetCompTemplate(),
                     setDisableGuidanceOnReload, getDisableGuidanceOnReload, kWeaponConsoleTag)

BF2_CONSOLE_PROPERTY(target.useDynamicVelocity, bool, activeSimpleTargetCompTemplate(),
                     setUseDynamicVelocity, getUseDynamicVelocity, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.minVelocity, float, activeSimpleTargetCompTemplate(),
                     setMinVelocity, getMinVelocity, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.maxVelocity, float, activeSimpleTargetCompTemplate(),
                     setMaxVelocity, getMaxVelocity, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(target.velocityModifier, float, activeSimpleTargetCompTemplate(),
                     setVelocityModifier, getVelocityModifier, kWeaponConsoleTag)

// DefaultSoundCompTemplate. The generated PE executors gate both properties through
// IID 50432/CID 38119 and address the template's own +0x0C/+0x10 fields through these accessors.
BF2_CONSOLE_PROPERTY(sound.noisy, bool, activeDefaultSoundCompTemplate(),
                     setNoisy, getNoisy, kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY(sound.maxSoundsPerBurst, int, activeDefaultSoundCompTemplate(),
                     setMaxSoundsPerBurst, getMaxSoundsPerBurst, kWeaponConsoleTag)

// Class-gated firearm properties for equipment type, deployment and HUD behavior.
BF2_CONSOLE_FIELD(weaponType,          int,   activeFireArm(), m_weaponType,          kWeaponConsoleTag)
BF2_CONSOLE_FIELD(isGasMask,           bool,  activeFireArm(), m_isGasMask,           kWeaponConsoleTag)
BF2_CONSOLE_FIELD(isNightVision,       bool,  activeFireArm(), m_isNightVision,       kWeaponConsoleTag)
BF2_CONSOLE_FIELD(deployAnimationTime, float, activeFireArm(), m_deployAnimationTime, kWeaponConsoleTag)
BF2_CONSOLE_FIELD(canFireGuiIndex,     int,   activeFireArm(), m_canFireGuiIndex,     kWeaponConsoleTag)
BF2_CONSOLE_FIELD(cannotFireGuiIndex,  int,   activeFireArm(), m_cannotFireGuiIndex,  kWeaponConsoleTag)
BF2_CONSOLE_FIELD(cannotFireTimer,     float, activeFireArm(), m_cannotFireTimer,     kWeaponConsoleTag)
BF2_CONSOLE_FIELD(crosshairFireTime,   float, activeFireArm(), m_crosshairFireTime,   kWeaponConsoleTag)

} // namespace world
} // namespace hfe
} // namespace dice
