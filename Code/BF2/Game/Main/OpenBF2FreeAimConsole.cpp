// [CHOSEN, not recovered] Client console of free aim: `openbf2.renderer.freeAim*`, `openbf2.hud.freeAim*`,
// `renderer.freeAim` and `openbf2.weapon.preset`. Not a recovered Battlefield 2 1.50 command. Client image only.
//
// A separate translation unit with its own list (R4 of the weapon handling combination design), so it does not
// touch the renderer bindings of Game/Module.cpp. Handed to the console registry by Core/ModuleRegistry.cpp.

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "../../Core/ConsoleObjectMacro.h"
#include "../../IO/Console/Console.h"
#include "BF2FreeAim.h"                 // [CHOSEN, not recovered] (openbf2.)renderer.freeAim*

#include <string>

namespace dice {
namespace hfe {

namespace {

const char* const kFreeAimConsoleTag = "openbf2.freeaim.console";

// [CHOSEN, not recovered] Get and set functions for one free aim live value.
#define BF2_FREEAIM_TUNING(T, member)                                                              \
    T freeAimGet##member() { return ::dice::hfe::freeaim::tuning().member; }                       \
    void freeAimSet##member(T value) { ::dice::hfe::freeaim::tuning().member = value; }
BF2_FREEAIM_TUNING(int, Ads)
BF2_FREEAIM_TUNING(float, AdsYaw)
BF2_FREEAIM_TUNING(float, AdsPitch)
BF2_FREEAIM_TUNING(float, AdsShare)
BF2_FREEAIM_TUNING(float, AdsMinFov)
BF2_FREEAIM_TUNING(float, AdsZoomTime)
BF2_FREEAIM_TUNING(float, SwayOnWeapon)
BF2_FREEAIM_TUNING(float, RecoilOnWeapon)
BF2_FREEAIM_TUNING(float, AdsSwayOnWeapon)
BF2_FREEAIM_TUNING(float, AdsRecoilOnWeapon)
BF2_FREEAIM_TUNING(float, RecoilCounter)
BF2_FREEAIM_TUNING(int, Bipod)
BF2_FREEAIM_TUNING(float, AdsRecoilLimit)
BF2_FREEAIM_TUNING(float, YawLimit)
BF2_FREEAIM_TUNING(float, PitchLimit)
BF2_FREEAIM_TUNING(float, CameraShare)
BF2_FREEAIM_TUNING(int, Shape)
BF2_FREEAIM_TUNING(float, ZoomTime)
BF2_FREEAIM_TUNING(float, SprintTime)
BF2_FREEAIM_TUNING(int, SprintCenter)
BF2_FREEAIM_TUNING(int, Rose)
BF2_FREEAIM_TUNING(int, HitIndicator)
BF2_FREEAIM_TUNING(int, HideSights)
// [CHOSEN, not recovered] openbf2.weapon.preset still|truefreeaim|default: the client part of the weapon
// handling presets (the server part is openbf2.sv.weapon.preset). It switches free aim on and fills the
// values a weapon did not set; a single command typed afterwards changes one value.
std::string weaponPresetGet() { return ::dice::hfe::freeaim::presetName(); }
void weaponPresetSet(const std::string& name)
{
    if (!::dice::hfe::freeaim::setPreset(name) && io::mainConsole)
        io::mainConsole->output("openbf2.weapon.preset: still, truefreeaim or default");
}

#undef BF2_FREEAIM_TUNING

} // namespace

// [CHOSEN, not recovered] Free aim from the hip: the client's on/off switch, under the first name.
// The values per weapon are the FreeAimComp lines in its tweak. Access level 1: the typed console
// only reaches access-1 objects.
BF2_CONSOLE_OBJECT("renderer", 1, 0)
BF2_CONSOLE_PROPERTY_FN(freeAim, int, true, ::dice::hfe::freeaim::getEnabled(),
                        ::dice::hfe::freeaim::setEnabled, kFreeAimConsoleTag)

// [CHOSEN, not recovered] The openbf2.* name of the switch, for settings/openbf2-clientsettings.con
// and the console. The console splits at the first dot, so the object is "openbf2" and the rest
// belongs to the function name.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAim", int, true, ::dice::hfe::freeaim::getEnabled(),
                              ::dice::hfe::freeaim::setEnabled, kFreeAimConsoleTag)
// The free aim live values (BF2FreeAim.h, Tuning): feature switches, console replacements for the
// weapon values (below 0 keeps the weapon's), and free aim while zoomed.
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAds", int, true, freeAimGetAds(),
                              freeAimSetAds, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsYaw", float, true, freeAimGetAdsYaw(),
                              freeAimSetAdsYaw, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsPitch", float, true, freeAimGetAdsPitch(),
                              freeAimSetAdsPitch, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsShare", float, true, freeAimGetAdsShare(),
                              freeAimSetAdsShare, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsMinFov", float, true, freeAimGetAdsMinFov(),
                              freeAimSetAdsMinFov, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsZoomTime", float, true, freeAimGetAdsZoomTime(),
                              freeAimSetAdsZoomTime, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSwayOnWeapon", float, true, freeAimGetSwayOnWeapon(),
                              freeAimSetSwayOnWeapon, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimRecoilOnWeapon", float, true, freeAimGetRecoilOnWeapon(),
                              freeAimSetRecoilOnWeapon, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsSwayOnWeapon", float, true, freeAimGetAdsSwayOnWeapon(),
                              freeAimSetAdsSwayOnWeapon, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsRecoilOnWeapon", float, true, freeAimGetAdsRecoilOnWeapon(),
                              freeAimSetAdsRecoilOnWeapon, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimRecoilCounter", float, true, freeAimGetRecoilCounter(),
                              freeAimSetRecoilCounter, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsRecoilLimit", float, true, freeAimGetAdsRecoilLimit(),
                              freeAimSetAdsRecoilLimit, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("weapon.preset", std::string, true, weaponPresetGet(),
                              weaponPresetSet, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimBipod", int, true, freeAimGetBipod(),
                              freeAimSetBipod, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimYawLimit", float, true, freeAimGetYawLimit(),
                              freeAimSetYawLimit, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimPitchLimit", float, true, freeAimGetPitchLimit(),
                              freeAimSetPitchLimit, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimCameraShare", float, true, freeAimGetCameraShare(),
                              freeAimSetCameraShare, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimShape", int, true, freeAimGetShape(),
                              freeAimSetShape, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimZoomTime", float, true, freeAimGetZoomTime(),
                              freeAimSetZoomTime, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSprintTime", float, true, freeAimGetSprintTime(),
                              freeAimSetSprintTime, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSprintCenter", int, true, freeAimGetSprintCenter(),
                              freeAimSetSprintCenter, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimRose", int, true, freeAimGetRose(),
                              freeAimSetRose, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimHitIndicator", int, true, freeAimGetHitIndicator(),
                              freeAimSetHitIndicator, kFreeAimConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimHideSights", int, true, freeAimGetHideSights(),
                              freeAimSetHideSights, kFreeAimConsoleTag)
// openbf2.hud.freeAimCrosshair -1/0/1 (default -1, the weapon's): the hip crosshair follows the free aim weapon.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimCrosshair", int, true, ::dice::hfe::freeaim::getCrosshair(),
                              ::dice::hfe::freeaim::setCrosshair, kFreeAimConsoleTag)

ConsoleObjectList& openBf2FreeAimConsoleObjects()
{
    return consoleBindingList(kFreeAimConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
