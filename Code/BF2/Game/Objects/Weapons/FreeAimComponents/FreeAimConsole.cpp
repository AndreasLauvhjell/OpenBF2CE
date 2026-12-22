// [CHOSEN, not recovered] Console of free aim, in its own translation unit so the branch touches no other console
// file: the `ObjectTemplate.freeAim.*` tweak properties. They register in the list of the world object templates
// (see ModuleWorldObjTemplGame.cpp), as the sway console does.

#include "FreeAimCompTemplate.h"

#include "../../../../Core/ConsoleObjectMacro.h"
#include "../../../../Core/Ids.h"
#include "../../../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplateComponent

namespace dice {
namespace hfe {
namespace world {

namespace {

// Keep this tag equal to the one ModuleWorldObjTemplGame.cpp uses for the weapon bindings.
const char* const kWeaponConsoleTag = "world.objTemplGame";

FreeAimCompTemplate* activeFreeAimCompTemplate()
{
    return static_cast<FreeAimCompTemplate*>(
        getActiveTemplateComponent(IID_IWeaponFreeAimCompTemplate, CID_FreeAimCompTemplate));
}

} // namespace

BF2_CONSOLE_OBJECT("objectTemplate", 2, 16)

// [CHOSEN, not recovered] the `ObjectTemplate.freeAim.*` properties of FreeAimComp.
#define BF2_FREEAIM_PROPERTY(fnName, T, member)                                                    \
    BF2_CONSOLE_FIELD(fnName, T, activeFreeAimCompTemplate(), member, kWeaponConsoleTag)
BF2_FREEAIM_PROPERTY(freeAim.shape,       FreeAimShape, shape)
BF2_FREEAIM_PROPERTY(freeAim.yawLimit,    float,        yawLimit)
BF2_FREEAIM_PROPERTY(freeAim.pitchLimit,  float,        pitchLimit)
BF2_FREEAIM_PROPERTY(freeAim.zoomTime,    float,        zoomTime)
BF2_FREEAIM_PROPERTY(freeAim.cameraShare, float,        cameraShare)
BF2_FREEAIM_PROPERTY(freeAim.sprintTime,  float,        sprintTime)
BF2_FREEAIM_PROPERTY(freeAim.ads, int,         ads)
BF2_FREEAIM_PROPERTY(freeAim.adsYawLimit, float,       adsYawLimit)
BF2_FREEAIM_PROPERTY(freeAim.adsPitchLimit, float,       adsPitchLimit)
BF2_FREEAIM_PROPERTY(freeAim.adsCameraShare, float,       adsCameraShare)
BF2_FREEAIM_PROPERTY(freeAim.adsZoomTime, float,       adsZoomTime)
BF2_FREEAIM_PROPERTY(freeAim.adsRecoilLimit, float,    adsRecoilLimit)
BF2_FREEAIM_PROPERTY(freeAim.sprintCenter, int,         sprintCenter)
BF2_FREEAIM_PROPERTY(freeAim.crosshair, int,         crosshair)
BF2_FREEAIM_PROPERTY(freeAim.rose, int,         rose)
BF2_FREEAIM_PROPERTY(freeAim.hitIndicator, int,         hitIndicator)
BF2_FREEAIM_PROPERTY(freeAim.hideSights, int,         hideSights)
BF2_FREEAIM_PROPERTY(freeAim.swayOnWeapon, float,        swayOnWeapon)
BF2_FREEAIM_PROPERTY(freeAim.recoilOnWeapon, float,        recoilOnWeapon)
BF2_FREEAIM_PROPERTY(freeAim.adsSwayOnWeapon, float,        adsSwayOnWeapon)
BF2_FREEAIM_PROPERTY(freeAim.adsRecoilOnWeapon, float,        adsRecoilOnWeapon)
BF2_FREEAIM_PROPERTY(freeAim.recoilCounter, float,        recoilCounter)
BF2_FREEAIM_PROPERTY(freeAim.bipod, int,          bipod)
#undef BF2_FREEAIM_PROPERTY

} // namespace world
} // namespace hfe
} // namespace dice
