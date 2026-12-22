// [CHOSEN, not recovered] Console of the weapon sway, in its own translation unit so the branch touches
// no other console file: the `ObjectTemplate.sway.*` tweak properties and the client commands
// `openbf2.sway.*`. Both register in the list of the world object templates (see ModuleWorldObjTemplGame.cpp).

#include "DefaultSwayComp.h"

#include "../../../../Core/ConsoleObjectMacro.h"
#include "../../../../Core/Ids.h"
#include "../../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplateComponent

namespace dice {
namespace hfe {
namespace world {

namespace {

// Keep this tag equal to the one ModuleWorldObjTemplGame.cpp uses for the weapon bindings.
const char* const kWeaponConsoleTag = "world.objTemplGame";

DefaultSwayCompTemplate* activeDefaultSwayCompTemplate()
{
    return static_cast<DefaultSwayCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponSwayCompTemplate, CID_DefaultSwayCompTemplate));
}

} // namespace

BF2_CONSOLE_OBJECT("objectTemplate", 2, 16)

// [CHOSEN, not recovered] Sway port: the `ObjectTemplate.sway.*` properties of DefaultSwayComp.
#define BF2_SWAY_PROPERTY(fnName, T, member)                                                       \
    BF2_CONSOLE_FIELD(fnName, T, activeDefaultSwayCompTemplate(), member, kWeaponConsoleTag)
BF2_SWAY_PROPERTY(sway.pattern,                  SwayPattern, pattern)
BF2_SWAY_PROPERTY(sway.amplitudeX,               float,       amplitudeX)
BF2_SWAY_PROPERTY(sway.amplitudeY,               float,       amplitudeY)
BF2_SWAY_PROPERTY(sway.period,                   float,       period)
BF2_SWAY_PROPERTY(sway.amplitudeXMin,            float,       amplitudeXMin)
BF2_SWAY_PROPERTY(sway.amplitudeYMin,            float,       amplitudeYMin)
BF2_SWAY_PROPERTY(sway.periodRandom,             float,       periodRandom)
BF2_SWAY_PROPERTY(sway.angleMin,                 float,       angleMin)
BF2_SWAY_PROPERTY(sway.angleMax,                 float,       angleMax)
BF2_SWAY_PROPERTY(sway.angleEachLobe,            bool,        angleEachLobe)
BF2_SWAY_PROPERTY(sway.onlyWhenZoomed,           bool,        onlyWhenZoomed)
BF2_SWAY_PROPERTY(sway.fadeIn,                   float,       fadeIn)
BF2_SWAY_PROPERTY(sway.holdTime,                 float,       holdTime)
BF2_SWAY_PROPERTY(sway.holdCooldown,             float,       holdCooldown)
BF2_SWAY_PROPERTY(sway.holdMinMeter,             float,       holdMinMeter)
BF2_SWAY_PROPERTY(sway.holdStrength,             float,       holdStrength)
BF2_SWAY_PROPERTY(sway.holdFadeTime,             float,       holdFadeTime)
BF2_SWAY_PROPERTY(sway.holdZoomFactor,           float,       holdZoomFactor)
BF2_SWAY_PROPERTY(sway.holdZoomTime,             float,       holdZoomTime)
BF2_SWAY_PROPERTY(sway.poseScaleCrouchOverwrite, float,       poseScaleCrouchOverwrite)
BF2_SWAY_PROPERTY(sway.poseScaleProneOverwrite,  float,       poseScaleProneOverwrite)
BF2_SWAY_PROPERTY(sway.deployedBipodScale,       float,       deployedBipodScale)
#undef BF2_SWAY_PROPERTY

// [CHOSEN, not recovered] Client commands. The console splits at the first dot, so the object is "openbf2"
// (access 1, usable from the typed console).
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
// openbf2.sway.scale 0..10 (default 1): the live strength of every weapon's sway. 0 is off.
BF2_CONSOLE_PROPERTY_FN_NAMED("sway.scale", float, true, swayScale(), setSwayScale, kWeaponConsoleTag)
// openbf2.sway.suppression 0|1 and openbf2.sway.suppressionScale 0..10: suppression makes the sway
// stronger. They act only when a suppression source is registered (setSwaySuppressionSource).
BF2_CONSOLE_PROPERTY_FN_NAMED("sway.suppression", bool, true, suppressionSway(), setSuppressionSway,
                              kWeaponConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sway.suppressionScale", float, true, suppressionSwayScale(),
                              setSuppressionSwayScale, kWeaponConsoleTag)
// openbf2.sway.mouseOverrides 0|1: 0 (default) adds the sway to the mouse movement, 1 is BF2142 (a larger
// mouse movement drops it).
BF2_CONSOLE_PROPERTY_FN_NAMED("sway.mouseOverrides", bool, true, swayMouseOverrides(),
                              setSwayMouseOverrides, kWeaponConsoleTag)

} // namespace world
} // namespace hfe
} // namespace dice
