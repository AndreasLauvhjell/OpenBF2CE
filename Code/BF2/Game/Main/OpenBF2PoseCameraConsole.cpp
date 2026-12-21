// [CHOSEN, not recovered] Console switches of the timed first-person pose camera
// (Game/Objects/Game/PoseCameraTransition.h). Not recovered Battlefield 2 1.50 commands.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"
#include "../Objects/Game/PoseCameraTransition.h"

namespace dice {
namespace hfe {

namespace {
const char* const kPoseCameraConsoleTag = "openbf2.camera.console";
}

// Access 1, so the typed in-game console can use it. The object is plain "openbf2": the console
// splits an object name at the first dot.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

#if DEDICATED
#define BF2_POSECAMERA_NAME(name) "sv.camera." name
#else
#define BF2_POSECAMERA_NAME(name) "camera." name
#endif

// 0/1: pose changes move the eye over a fixed time (1, default) or with the retail ease (0).
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_POSECAMERA_NAME("poseTransitionTime"), bool, true,
                              posecamera::enabled(), posecamera::setEnabled, kPoseCameraConsoleTag)
// Seconds to or from prone, 0..3.
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_POSECAMERA_NAME("proneTransitionSeconds"), float, true,
                              posecamera::proneSeconds(), posecamera::setProneSeconds, kPoseCameraConsoleTag)
// Seconds between stand and crouch, 0..3.
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_POSECAMERA_NAME("crouchTransitionSeconds"), float, true,
                              posecamera::crouchSeconds(), posecamera::setCrouchSeconds, kPoseCameraConsoleTag)

// 0/1: going prone follows the head height of the animation, about 0.3 to 0.6 s (1, default).
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_POSECAMERA_NAME("proneHeadCurve"), bool, true,
                              posecamera::headCurve(), posecamera::setHeadCurve, kPoseCameraConsoleTag)
// 0/1: with proneHeadCurve, getting up follows the head too, 0.67 s (1, default).
BF2_CONSOLE_PROPERTY_FN_NAMED(BF2_POSECAMERA_NAME("proneGetUpHeadCurve"), bool, true,
                              posecamera::getUpCurve(), posecamera::setGetUpCurve, kPoseCameraConsoleTag)

#undef BF2_POSECAMERA_NAME

// 0/1: no firing while going prone (1, default). The server decides; the client's copy keeps its
// prediction in step, so keep both equal.
#if DEDICATED
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.pose.blockFireWhileGoingProne", bool, true,
                              posecamera::blockDiveFire(), posecamera::setBlockDiveFire, kPoseCameraConsoleTag)
#else
BF2_CONSOLE_PROPERTY_FN_NAMED("pose.blockFireWhileGoingProne", bool, true,
                              posecamera::blockDiveFire(), posecamera::setBlockDiveFire, kPoseCameraConsoleTag)
#endif

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2PoseCameraConsoleObjects()
{
    return consoleBindingList(kPoseCameraConsoleTag);
}

} // namespace hfe
} // namespace dice
