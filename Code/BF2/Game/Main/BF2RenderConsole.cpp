// Client console bindings for renderer.listScreenModes and renderer.screenMode.
// The renderer DLL registers additional commands under the same console object.
// [CHOSEN] [PLATFORM] These bindings are client-only here; the dedicated ELF retains
// inactive bindings, so its error text differs from this build's unknown-command response.

#include "../../Core/BuildConfig.h"

#if !DEDICATED

#include "../../Core/ConsoleObjectMacro.h"
#include "../../IO/Console/Console.h"
#include "BF2ClientSeams.h"             // dice::hfe::BF2Render and g_bf2Render (ds:0x9A5580)
#include "BF2FreeAim.h"                 // [CHOSEN, not recovered] (openbf2.)renderer.freeAim*

#include <string>

namespace dice {
namespace hfe {

namespace {

// Stands in for the original's file-scope list (ELF 0x8B1704C, shared with maplist and sv, whose
// tree halves keep their own tags too). ModuleGame::init must register it - see the accessor below.
const char* const kBF2RenderConsoleTag = "hfe.renderer";

// ConsoleClass607's target, read from the PE executor 0x428CFB: `if (argCount == 0)
// { hasReturnValue = 0; g_bf2Render->+0x24(); }`. The receiver is NOT re-tested there - the
// null case is isObjectActive's (0x428D87, `g_bf2Render != 0`), upstream, exactly as below.
void rendererListScreenModes()
{
    ::dice::hfe::g_bf2Render->listScreenModes();                    // +0x24
}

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

// SetConsoleClassDefaults("renderer", 2, 0) - PE 0x84381D, ELF 0x87B2573.
BF2_CONSOLE_OBJECT("renderer", 2, 0)

// Builds the renderer's mode list when a renderer exists. The original listing
// output is compiled out, so this zero-argument command prints nothing.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(listScreenModes, rendererListScreenModes,
                                   ::dice::hfe::g_bf2Render != 0, kBF2RenderConsoleTag)

// Gets or selects the renderer's display-mode index. An out-of-range write is fatal;
// 1 is the initial unselected value, not a valid mode to set.
BF2_CONSOLE_PROPERTY(screenMode, int, ::dice::hfe::g_bf2Render, setDisplayMode, getDisplayModeIndex,
                     kBF2RenderConsoleTag)

// [CHOSEN, not recovered] Free aim from the hip: the client's on/off switch, under the first name.
// The values per weapon are the FreeAimComp lines in its tweak. Access level 1: the typed console
// only reaches access-1 objects.
BF2_CONSOLE_OBJECT("renderer", 1, 0)
BF2_CONSOLE_PROPERTY_FN(freeAim, int, true, ::dice::hfe::freeaim::getEnabled(),
                        ::dice::hfe::freeaim::setEnabled, kBF2RenderConsoleTag)

// [CHOSEN, not recovered] The openbf2.* name of the switch, for settings/openbf2-clientsettings.con
// and the console. The console splits at the first dot, so the object is "openbf2" and the rest
// belongs to the function name.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAim", int, true, ::dice::hfe::freeaim::getEnabled(),
                              ::dice::hfe::freeaim::setEnabled, kBF2RenderConsoleTag)
// The free aim live values (BF2FreeAim.h, Tuning): feature switches, console replacements for the
// weapon values (below 0 keeps the weapon's), and free aim while zoomed.
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAds", int, true, freeAimGetAds(),
                              freeAimSetAds, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsYaw", float, true, freeAimGetAdsYaw(),
                              freeAimSetAdsYaw, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsPitch", float, true, freeAimGetAdsPitch(),
                              freeAimSetAdsPitch, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsShare", float, true, freeAimGetAdsShare(),
                              freeAimSetAdsShare, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsMinFov", float, true, freeAimGetAdsMinFov(),
                              freeAimSetAdsMinFov, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsZoomTime", float, true, freeAimGetAdsZoomTime(),
                              freeAimSetAdsZoomTime, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSwayOnWeapon", float, true, freeAimGetSwayOnWeapon(),
                              freeAimSetSwayOnWeapon, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimRecoilOnWeapon", float, true, freeAimGetRecoilOnWeapon(),
                              freeAimSetRecoilOnWeapon, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsSwayOnWeapon", float, true, freeAimGetAdsSwayOnWeapon(),
                              freeAimSetAdsSwayOnWeapon, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsRecoilOnWeapon", float, true, freeAimGetAdsRecoilOnWeapon(),
                              freeAimSetAdsRecoilOnWeapon, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimRecoilCounter", float, true, freeAimGetRecoilCounter(),
                              freeAimSetRecoilCounter, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsRecoilLimit", float, true, freeAimGetAdsRecoilLimit(),
                              freeAimSetAdsRecoilLimit, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("weapon.preset", std::string, true, weaponPresetGet(),
                              weaponPresetSet, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimBipod", int, true, freeAimGetBipod(),
                              freeAimSetBipod, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimYawLimit", float, true, freeAimGetYawLimit(),
                              freeAimSetYawLimit, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimPitchLimit", float, true, freeAimGetPitchLimit(),
                              freeAimSetPitchLimit, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimCameraShare", float, true, freeAimGetCameraShare(),
                              freeAimSetCameraShare, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimShape", int, true, freeAimGetShape(),
                              freeAimSetShape, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimZoomTime", float, true, freeAimGetZoomTime(),
                              freeAimSetZoomTime, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSprintTime", float, true, freeAimGetSprintTime(),
                              freeAimSetSprintTime, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSprintCenter", int, true, freeAimGetSprintCenter(),
                              freeAimSetSprintCenter, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimRose", int, true, freeAimGetRose(),
                              freeAimSetRose, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimHitIndicator", int, true, freeAimGetHitIndicator(),
                              freeAimSetHitIndicator, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimHideSights", int, true, freeAimGetHideSights(),
                              freeAimSetHideSights, kBF2RenderConsoleTag)
// openbf2.hud.freeAimCrosshair -1/0/1 (default -1, the weapon's): the hip crosshair follows the free aim weapon.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimCrosshair", int, true, ::dice::hfe::freeaim::getCrosshair(),
                              ::dice::hfe::freeaim::setCrosshair, kBF2RenderConsoleTag)

// Handed to the console registry by ModuleGame::init / close (Core/ModuleRegistry.cpp) beside the
// other halves of the 0x8B1704C list, under `#if !DEDICATED`.
ConsoleObjectList& bf2RenderConsoleObjects()
{
    return consoleBindingList(kBF2RenderConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !dedicated
