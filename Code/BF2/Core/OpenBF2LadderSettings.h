// [CHOSEN, not recovered] Personal mod: bot ladder test. Keys in the engine's settings repository,
// the one channel the engine and the AI module share without a new interface.

#ifndef CORE_OPENBF2LADDERSETTINGS_H
#define CORE_OPENBF2LADDERSETTINGS_H

namespace dice {
namespace hfe {

// Written by the console (openbf2.sv.ai.bot.ladderTest*, Game/Main/OpenBF2LadderConsole.cpp), read by
// the AI module and by Game/GameServer/LadderTestServer.cpp.
// Int, default 0. 1 = the test bots leave orders and combat and use ladders.
static const char* const kLadderTestSetting = "openbf2LadderTest";
// Int, default 1 (sniper). The kit that takes part; -1 = every bot.
static const char* const kLadderTestKitSetting = "openbf2LadderTestKit";
// Float, seconds, default 20. How long a test bot stays on top before it climbs down.
static const char* const kLadderTestHoldSetting = "openbf2LadderTestHold";

// Written by the server each frame the test is on, read by the AI module.
// String: one ladder per ';', "id x y z bottom top forwardX forwardZ" (metres, world space).
static const char* const kLadderListSetting = "openbf2LadderList";
// String: one living human soldier or vehicle per ';', "x y z".
static const char* const kLadderHumansSetting = "openbf2LadderHumans";
// Bool: whether the AI module may write the ladder log (follows openbf2.sv.debug.log).
static const char* const kLadderLogSetting = "openbf2LadderLog";

static const int kLadderTestKitDefault = 1;
static const float kLadderTestHoldDefault = 20.0f;

// Engine ladder geometry used by the AI module (Ladder.cpp tunables "ladder-exit-offset",
// "ladder-top-exit-offset" and the +1.01 lift of LadderContainer::_getExitPosition).
static const float kLadderExitOffset = 0.75f;
static const float kLadderExitLift = 1.01f;

} // namespace hfe
} // namespace dice

#endif // CORE_OPENBF2LADDERSETTINGS_H
