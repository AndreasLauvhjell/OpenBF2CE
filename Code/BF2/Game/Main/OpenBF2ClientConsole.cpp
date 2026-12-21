// [CHOSEN, not recovered] Client side of the `openbf2.*` console object: the audio callout and grenade
// spot switches of the audio-logic-improvements branch. This is an OpenBF2 extension, not a recovered
// Battlefield 2 1.50 command; no retail image defines it.
//
// Only these playback switches are bound here. The dedicated-server binding (Game/Main/OpenBF2Console.cpp,
// which can load native modules) stays out of the client, as its safety model requires; this file adds
// no command that loads code or changes the network.
//
// The values are client-local. They are set from the in-game console, or from a console script the
// client runs. A change takes effect at the next callout or spot; nothing is saved by the game itself.
#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../IO/Console/Console.h"
#include "../Objects/CalloutSettings.h"
#include "../../Menu/GrenadeSpotSettings.h"

namespace dice {
namespace hfe {

namespace {
const char* const kOpenBf2ClientConsoleTag = "openbf2.clientconsole";
} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.callout.* - your own weapon callouts (Game/Objects/CalloutSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.reload", bool, true, callout_settings::settings().reload,
                              callout_settings::setReload, kOpenBf2ClientConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.reloadLaunchers", bool, true, callout_settings::settings().reloadLaunchers,
                              callout_settings::setReloadLaunchers, kOpenBf2ClientConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.reloadMinInterval", int, true, callout_settings::settings().reloadMinSeconds,
                              callout_settings::setReloadMinSeconds, kOpenBf2ClientConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.packOnlyWhenEmpty", bool, true, callout_settings::settings().packOnlyWhenEmpty,
                              callout_settings::setPackOnlyWhenEmpty, kOpenBf2ClientConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.recharging", bool, true, callout_settings::settings().recharging,
                              callout_settings::setRecharging, kOpenBf2ClientConsoleTag)

// openbf2.audio.own*CleanVoice - your own spot shouts, requests, orders and confirms in your clean voice.
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.ownSpotCleanVoice", bool, true, callout_settings::settings().ownSpotCleanVoice,
                              callout_settings::setOwnSpotCleanVoice, kOpenBf2ClientConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.ownRequestCleanVoice", bool, true, callout_settings::settings().ownRequestCleanVoice,
                              callout_settings::setOwnRequestCleanVoice, kOpenBf2ClientConsoleTag)

// openbf2.spot.* - grenade spotting with the comm rose (Menu/GrenadeSpotSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("spot.grenade", bool, true, grenade_spot_settings::grenade(),
                              grenade_spot_settings::setGrenade, kOpenBf2ClientConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("spot.ownGrenade", bool, true, grenade_spot_settings::ownGrenade(),
                              grenade_spot_settings::setOwnGrenade, kOpenBf2ClientConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("spot.grenadeLaunchers", bool, true, grenade_spot_settings::grenadeLaunchers(),
                              grenade_spot_settings::setGrenadeLaunchers, kOpenBf2ClientConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("spot.grenadeRange", int, true, grenade_spot_settings::grenadeRange(),
                              grenade_spot_settings::setGrenadeRange, kOpenBf2ClientConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ClientConsoleObjects()
{
    return consoleBindingList(kOpenBf2ClientConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
