// [CHOSEN, not recovered] Console of the suppression template components: the `ObjectTemplate.suppression.*` and
// `ObjectTemplate.suppressionMeter.*` tweak properties (Game/Objects/SuppressionCompTemplates.h). In its own
// translation unit so the branch touches no other console file; it registers in the list of the base object
// templates (see Base/ModuleWorldObjTemplBase.cpp), as the sway console does.

#include "SuppressionCompTemplates.h"

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/Ids.h"
#include "../../Scene/Object/ObjectTemplateUtil.h"     // world::getActiveTemplateComponent

namespace dice {
namespace hfe {
namespace world {

namespace {

// Keep this tag equal to kObjTemplBaseConsoleTag in Base/ModuleWorldObjTemplBase.cpp.
const char* const kObjTemplBaseConsoleTag = "world.objTemplBase";

ProjectileSuppressionCompTemplate* activeProjectileSuppression()
{
    return static_cast<ProjectileSuppressionCompTemplate*>(
        getActiveTemplateComponent(IID_IProjectileSuppressionCompTemplate));
}

SuppressionMeterCompTemplate* activeSuppressionMeter()
{
    return static_cast<SuppressionMeterCompTemplate*>(
        getActiveTemplateComponent(IID_ISuppressionMeterCompTemplate));
}

} // namespace

BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

BF2_CONSOLE_PROPERTY(suppression.nearMiss, float, activeProjectileSuppression(), setNearMiss, getNearMiss, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(suppression.explosion, float, activeProjectileSuppression(), setExplosion, getExplosion, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(suppression.explosionHold, float, activeProjectileSuppression(), setExplosionHold, getExplosionHold, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(suppressionMeter.size, float, activeSuppressionMeter(), setSize, getSize, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(suppressionMeter.lockTime, float, activeSuppressionMeter(), setLockTime, getLockTime, kObjTemplBaseConsoleTag)
BF2_CONSOLE_PROPERTY(suppressionMeter.reductionPerSecond, int, activeSuppressionMeter(), setReductionPerSecond, getReductionPerSecond, kObjTemplBaseConsoleTag)

} // namespace world
} // namespace hfe
} // namespace dice
