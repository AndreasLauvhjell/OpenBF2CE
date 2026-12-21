// [CHOSEN, not recovered] OpenBF2 server network settings (openbf2.sv.*). See NetTuning.h for the
// settings table. This translation unit holds the setting state, the presets, the settings-file
// load, the Windows timer resolution and, in the dedicated image, the console bindings.

#include "NetTuning.h"
#include "../../Core/RecoilSettings.h"   // [CHOSEN, not recovered] openbf2.sv.recoil.firstFrameKickRestored
#include "../Common/OpenBF2Channel.h"    // serverRecoilSettingsChanged
#include "../../Core/DeviationVisibleSettings.h" // [CHOSEN, not recovered] openbf2.sv.deviation.*

#include "GameServer.h"
#include "../Common/ClientConnection.h"
#include "../Common/GhostManager.h"
#include "../Common/OpenBF2Channel.h"              // serverCapabilitiesChanged
#include "../Utility/Vars.h"
#include "../../Physics/LatencyCompensation.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Core/System.h"
#include "../../IO/File/FileManager.h"
#include "../../IO/Console/Console.h"
#include "../../Core/ConsoleObjectMacro.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include "../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants

#if DEDICATED && defined(_WIN32)
// The multimedia timer API, declared here so <windows.h> is not pulled into this TU.
extern "C" __declspec(dllimport) unsigned int __stdcall timeBeginPeriod(unsigned int period);
extern "C" __declspec(dllimport) unsigned int __stdcall timeEndPeriod(unsigned int period);
#  if defined(_MSC_VER)
#    pragma comment(lib, "winmm.lib")
#  endif
// Process power throttling (Windows 10 1709+ / 11), declared here for the same reason and resolved
// at run time so the server still starts on older Windows. Values from the Windows SDK
// (processthreadsapi.h): ProcessPowerThrottling = 4, PROCESS_POWER_THROTTLING_CURRENT_VERSION = 1,
// PROCESS_POWER_THROTTLING_EXECUTION_SPEED = 0x1, PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION = 0x4.
extern "C" __declspec(dllimport) void* __stdcall GetModuleHandleA(const char* moduleName);
extern "C" __declspec(dllimport) void* __stdcall GetProcAddress(void* module, const char* procName);
extern "C" __declspec(dllimport) void* __stdcall GetCurrentProcess();
extern "C" __declspec(dllimport) unsigned long __stdcall GetLastError();
#endif

namespace dice {
namespace hfe {

extern SettingsRepostitory* settings;

namespace net_tuning {

namespace {

// One integer, float or bool setting: its explicit value and whether it was set explicitly.
template <typename T>
struct Setting
{
    T    value;
    bool explicitSet;
};

struct State
{
    Profile         profile;
    Setting<int>    updateRate;
    Setting<int>    packetSize;
    Setting<int>    ghostsPerPacket;
    Setting<int>    maxGhosts;
    Setting<int>    scopeBudget;
    Setting<float>  viewDistanceMargin;
    Setting<bool>   highResTimer;
    Setting<bool>   explosionSoldiers;
    Setting<bool>   botInputIndex;
    Setting<float>  latencyCompExtra;
    Setting<int>    interpMin;
    Setting<bool>   hitConfirmDetails;
    float           latencyCompExtraBase;      // auto latencyCompExtra: fixed part (s)
    float           latencyCompExtraPerTick;   // auto latencyCompExtra: part at 30 Hz (s), x 30/rate
    float           limiterSpinMs;             // the limiter's spin margin before a tick deadline (ms)
    Setting<bool>   hitDetailsToOthers;
    Setting<bool>   realShots;
    float           realShotsRange;            // m, 0 = any distance
    float           latencyCompExtraBase;      // auto latencyCompExtra: fixed part (s)
    float           latencyCompExtraPerTick;   // auto latencyCompExtra: part at 30 Hz (s), x 30/rate
    float           limiterSpinMs;             // the limiter's spin margin before a tick deadline (ms)
    bool            latencyMaxExplicit;
    bool            pingFactorExplicit;
    bool            timerActive;
    bool            tickRateLocked;   // set once init has run the settings file
    GameServer*     server;

    State()
        : profile(PROFILE_RETAIL)
        , latencyMaxExplicit(false)
        , pingFactorExplicit(false)
        , timerActive(false)
        , tickRateLocked(false)
        , server(0)
    {
        updateRate.value = 0;            updateRate.explicitSet = false;
        packetSize.value = 0;            packetSize.explicitSet = false;
        ghostsPerPacket.value = 0;       ghostsPerPacket.explicitSet = false;
        maxGhosts.value = 0;             maxGhosts.explicitSet = false;
        scopeBudget.value = 0;           scopeBudget.explicitSet = false;
        viewDistanceMargin.value = 0.0f; viewDistanceMargin.explicitSet = false;
        highResTimer.value = false;      highResTimer.explicitSet = false;
        explosionSoldiers.value = false; explosionSoldiers.explicitSet = false;
        botInputIndex.value = false;     botInputIndex.explicitSet = false;
        latencyCompExtra.value = 0.0f;   latencyCompExtra.explicitSet = false;
        interpMin.value = 0;             interpMin.explicitSet = false;
        hitConfirmDetails.value = false; hitConfirmDetails.explicitSet = false;
        latencyCompExtraBase = 0.006f;
        latencyCompExtraPerTick = 0.016f;
        limiterSpinMs = 1.0f;
        hitDetailsToOthers.value = false;   hitDetailsToOthers.explicitSet = false;
        realShots.value = false;         realShots.explicitSet = false;
        realShotsRange = 1000.0f;
        latencyCompExtraBase = 0.006f;
        latencyCompExtraPerTick = 0.016f;
        limiterSpinMs = 1.0f;
    }
};

State& state()
{
    static State value;
    return value;
}

// Ghost-id pressure per connection id.
struct GhostPressure
{
    float  rangeFactor;
    bool   warned80;
    double lastDegradeLog;
};

std::map<int, GhostPressure>& pressure()
{
    static std::map<int, GhostPressure> value;
    return value;
}

template <typename T>
T pick(const Setting<T>& setting, T retailValue, T openbf2Value)
{
    if (setting.explicitSet)
        return setting.value;
    return state().profile == PROFILE_OPENBF2 ? openbf2Value : retailValue;
}

int clampInt(int value, int lo, int hi)
{
    return value < lo ? lo : (value > hi ? hi : value);
}

std::string floatText(float value)
{
    std::ostringstream out;
    out << value;
    return out.str();
}

void report(const std::string& text)
{
    std::fprintf(stderr, "[openbf2.sv] %s\n", text.c_str());
    std::fflush(stderr);
}

#if DEDICATED && defined(_WIN32)
// [CHOSEN, not recovered] Windows 11 ignores a process's timeBeginPeriod request while none of its
// windows is visible (power throttling), so a server whose console is hidden or minimised falls
// back to the 15.6 ms default timer: measured 2026-11-13, a 120 Hz server dropped to 64 ticks/s
// while the console was covered. Opting the process out of execution-speed and timer-resolution
// throttling keeps the 1 ms timer. Called once, together with timeBeginPeriod (highResTimer).
void optOutOfPowerThrottling()
{
    struct ProcessPowerThrottlingState
    {
        unsigned long version;
        unsigned long controlMask;
        unsigned long stateMask;
    };
    typedef int (__stdcall *SetProcessInformationFn)(void* process, int informationClass,
                                                     void* information, unsigned long size);
    const int kProcessPowerThrottling = 4;
    const unsigned long kExecutionSpeed = 0x1;
    const unsigned long kIgnoreTimerResolution = 0x4;

    void* const kernel = GetModuleHandleA("kernel32.dll");
    SetProcessInformationFn const setInformation = kernel
        ? reinterpret_cast<SetProcessInformationFn>(GetProcAddress(kernel, "SetProcessInformation"))
        : 0;
    if (!setInformation)
    {
        report("highResTimer: power-throttling opt-out not available on this Windows version");
        return;
    }
    // stateMask 0 = the controlled kinds of throttling are turned OFF for this process.
    ProcessPowerThrottlingState throttling = { 1, kExecutionSpeed | kIgnoreTimerResolution, 0 };
    if (setInformation(GetCurrentProcess(), kProcessPowerThrottling, &throttling, sizeof(throttling)))
    {
        report("highResTimer: power throttling disabled (timer stays at 1 ms when the console is hidden)");
        return;
    }
    // Older Windows 10 builds reject the timer-resolution bit; keep at least the execution-speed part.
    const unsigned long firstError = GetLastError();
    throttling.controlMask = kExecutionSpeed;
    if (setInformation(GetCurrentProcess(), kProcessPowerThrottling, &throttling, sizeof(throttling)))
        report("highResTimer: execution-speed throttling disabled; timer-resolution opt-out not supported (error "
               + std::to_string(firstError) + ")");
    else
        report("highResTimer: power-throttling opt-out failed (error " + std::to_string(GetLastError()) + ")");
}
#endif

// The Windows timer resolution follows highResTimer. Elsewhere it is a no-op.
void applyTimer()
{
    const bool wanted = pick(state().highResTimer, false, true);
#if DEDICATED && defined(_WIN32)
    if (wanted && !state().timerActive)
    {
        static bool throttlingDone = false;
        if (!throttlingDone)
        {
            throttlingDone = true;
            optOutOfPowerThrottling();
        }
        timeBeginPeriod(1);
        state().timerActive = true;
        report("highResTimer: timer resolution set to 1 ms");
    }
    else if (!wanted && state().timerActive)
    {
        timeEndPeriod(1);
        state().timerActive = false;
        report("highResTimer: timer resolution released");
    }
#else
    (void)wanted;
#endif
}

// Writes the preset lag-compensation values unless the alias was set explicitly. The retail profile
// leaves the cvars alone (so an earlier .con line still counts) unless an openbf2 preset was written
// before, in which case it restores the retail defaults.
void applyLatencyPreset()
{
    static bool openbf2PresetWritten = false;
    if (state().profile == PROFILE_RETAIL && !openbf2PresetWritten)
        return;
    if (state().profile == PROFILE_OPENBF2)
        openbf2PresetWritten = true;

    if (!state().latencyMaxExplicit)
    {
        // 0.3 s (the retail default) in both profiles: the auto-adjusted client interpolation alone
        // is 100-175 ms, so a lower cap clips every rewind (measured 100 % capped at 0.10).
        Vars::set("phy-latencyComp-max", floatText(0.3f));
    }
    if (!state().pingFactorExplicit)
    {
        // [CHOSEN, not recovered] openbf2: 0, retail: 0.5. Measured with both clients lagged at 0, 50
        // and 100 ms ping: 0.5 x ping over-rewinds (hitbox about 25 ms behind the drawn model at 100 ms),
        // because the auto-adjusted client interpolation, which the rewind already adds, grows with the
        // round trip. With 0 and latencyCompExtra 0.021 the hitbox stays on the drawn model at all three
        // pings (median within 2 ms). Data: META notes, server ping rounds 2026-11-11.
        Vars::set("phy-latencyComp-pingFactor", state().profile == PROFILE_OPENBF2 ? "0" : "0.5");
    }
}

// Publishes latencyCompExtra to LatencyCompensation::getLatency (read on every rewind).
void applyLatencyCompExtra()
{
    world::LatencyCompensation::m_extraLatency = latencyCompExtra();
    world::LatencyCompensation::m_minInterpolationMs = interpMin();
}

// Re-applies everything to the running server and its connections.
void applyAll()
{
    applyLatencyPreset();
    applyLatencyCompExtra();
    applyTimer();
    if (state().server)
        state().server->reapplyNetTuning();
    // Handshaked OpenBF2 clients learn when a setting changes what the server sends them.
    openbf2_channel::serverCapabilitiesChanged();
}

} // namespace

Profile profile()                 { return state().profile; }
const char* profileName()         { return state().profile == PROFILE_OPENBF2 ? "openbf2" : "retail"; }

int updateRate()
{
    // At most one packet per tick (30, 60, 120, 240 or 480 per second); the openbf2 profile default is the cap.
    // openbf2.sv.updateRate can set it lower, e.g. for a full server.
    const int cap   = tickrate::ticksPerSecond();
    const int value = pick(state().updateRate, 0, cap);
    return value <= 0 ? 0 : clampInt(value, 1, cap);
}

int tickRate()
{
    return tickrate::ticksPerSecond();
}

void setTickRate(int ticksPerSecond)
{
    if (state().tickRateLocked)
    {
        report("tickRate is fixed at server start (" + std::to_string(tickrate::ticksPerSecond())
               + " Hz); restart the server to change it - ignored " + std::to_string(ticksPerSecond));
        return;
    }
    if (!tickrate::setTicksPerSecond(ticksPerSecond))
    {
        report("tickRate " + std::to_string(ticksPerSecond) + " is not supported (30, 60, 120, 240 or 480) - ignored");
        return;
    }
    report("tickRate " + std::to_string(ticksPerSecond) + " Hz"
           + (ticksPerSecond >= 480 ? " - 480 needs a very powerful PC and an optimized server build, not recommended; 60 and 120 are enough"
              : ticksPerSecond >= 240 ? " - 240 needs a fast server CPU; 60 and 120 are enough" : ""));
}

int packetSize()
{
    const int value = pick(state().packetSize, 0, 1400);
    return value <= 0 ? 0 : clampInt(value, 64, kMaxPayloadBytes);
}

int ghostsPerPacket()
{
    return clampInt(pick(state().ghostsPerPacket, kRetailGhostsPerPacket, 255), 1, 255);
}

int maxGhosts()
{
    // Ghost ids are 16-bit on the server; the client never sees them (it keys on networkable ids).
    return clampInt(pick(state().maxGhosts, kGhostIdCount, 4096), kGhostIdCount, 32768);
}

int scopePassesPerFrame(int connectionCount)
{
    const int budget = pick(state().scopeBudget, 20, 0);
    if (budget > 0)
        return budget;
    // Automatic: every client still gets its 10 Hz pass (a third of the clients per 30 Hz frame),
    // spread across frames, with a small margin for clients that fell behind.
    return (connectionCount + 2) / 3 + 8;
}

float viewDistanceScale()
{
    const float margin = pick(state().viewDistanceMargin, 0.0f, 0.0f);
    return margin > 0.0f ? 1.0f + margin / 100.0f : 1.0f;
}

bool explosionLatencyCompSoldiers() { return pick(state().explosionSoldiers, false, true); }
bool botInputIndex()                { return pick(state().botInputIndex, false, true); }
bool hitConfirmDetails()            { return pick(state().hitConfirmDetails, false, true); }
bool hitDetailsToOthers()           { return pick(state().hitDetailsToOthers, false, true); }
bool realShots()                    { return pick(state().realShots, false, true); }
float realShotsRange()              { return state().realShotsRange; }


// [CHOSEN, not recovered] Tick-rate watchdog (log only). Counts the simulation ticks the dedicated
// server ran per wall-clock second; when the count stays below 90 % of openbf2.sv.tickRate for
// kTickDropSeconds seconds in a row it logs one warning, and one line when the rate is back
// (>= 95 % for kTickDropSeconds seconds). A hidden console on Windows 11 without the power-throttling
// opt-out, an overloaded CPU or a stalled disk all show up here.
void noteSimulationTicks(int ticks)
{
    const int kTickDropSeconds = 5;
    static double windowStart = -1.0;
    static int    windowTicks = 0;
    static int    lowSeconds  = 0;
    static int    okSeconds   = 0;
    static bool   warned      = false;

    if (!g_system)
        return;
    const double now = g_system->getWallClockTime();
    if (windowStart < 0.0)
    {
        windowStart = now;
        windowTicks = 0;
        return;
    }
    windowTicks += ticks;
    if (now - windowStart < 1.0)
        return;

    const int    target   = tickrate::ticksPerSecond();
    const double measured = windowTicks / (now - windowStart);
    windowStart = now;
    windowTicks = 0;

    if (measured < target * 0.90)
    {
        okSeconds = 0;
        if (++lowSeconds == kTickDropSeconds && !warned)
        {
            warned = true;
            report("WARNING: simulation runs at " + std::to_string(static_cast<int>(measured + 0.5))
                   + " of " + std::to_string(target) + " ticks/s for " + std::to_string(kTickDropSeconds)
                   + " s (hidden console / power throttling, CPU load or a stall)");
        }
    }
    else if (measured >= target * 0.95)
    {
        lowSeconds = 0;
        if (warned && ++okSeconds == kTickDropSeconds)
        {
            warned = false;
            report("simulation back at " + std::to_string(static_cast<int>(measured + 0.5)) + " of "
                   + std::to_string(target) + " ticks/s");
        }
    }
}

float latencyCompExtraBase()    { return state().latencyCompExtraBase; }
float latencyCompExtraPerTick() { return state().latencyCompExtraPerTick; }

// [CHOSEN, not recovered] The automatic latencyCompExtra: base + perTick x 30 / tickRate. The rewind
// error against the DRAWN (frame-interpolated) model has a part that does not depend on the tick
// rate and a part that shrinks with the tick length (the frame interpolator draws soldiers up to one
// tick behind). Measured zero points, moving targets at 0 ping:
//   30 Hz:  about 0.0216 s (vanilla-profile bias 21.6 ms; 0.021 over 979 shots, median -0.6 ms);
//   120 Hz: 0.006 / 0.009 / 0.010 / 0.011 / 0.014 gave medians -3.7 / -0.6 / +0.3 / +1.2 / +4.3 ms
//           (2026-11-13, 366-881 shots each, at 3.9 and 7.8 m/s), zero point 0.0095-0.010.
// Two points give base 0.006 and perTick 0.016: 0.022 at 30 Hz, 0.014 at 60 Hz (not measured yet),
// 0.010 at 120 Hz. Both parts are console settings, so the fit can be changed without a build.
static float automaticLatencyCompExtra()
{
    return state().latencyCompExtraBase + state().latencyCompExtraPerTick * tickrate::retailTickScale();
}

float latencyCompExtra()
{
    // openbf2 profile: the automatic value; retail profile: 0. An explicit value of 0 or more
    // overrides both; an explicit negative value (-1) selects the automatic value in either profile.
    const Setting<float>& setting = state().latencyCompExtra;
    float value;
    if (setting.explicitSet)
        value = setting.value < 0.0f ? automaticLatencyCompExtra() : setting.value;
    else
        value = state().profile == PROFILE_OPENBF2 ? automaticLatencyCompExtra() : 0.0f;
    return value < 0.0f ? 0.0f : (value > kMaxLatencyCompExtra ? kMaxLatencyCompExtra : value);
}

int interpMin()
{
    // 0 in both profiles: the retail rewind. An admin of a mixed server can raise it so a client
    // that reports a short interpolation time is not rewound less than a retail client.
    const int value = pick(state().interpMin, 0, 0);
    return value < 0 ? 0 : (value > kMaxInterpMin ? kMaxInterpMin : value);
}

int streamBytes()
{
    const int bytes = packetSize();
    return bytes > kRetailStreamBytes ? bytes : kRetailStreamBytes;
}

std::string setProfile(const std::string& name)
{
    if (name == "retail")
        state().profile = PROFILE_RETAIL;
    else if (name == "openbf2")
        state().profile = PROFILE_OPENBF2;
    else
        return "openbf2.sv.netProfile: unknown profile '" + name + "' (use retail or openbf2)";
    report(std::string("netProfile ") + profileName());
    applyAll();
    return std::string();
}

void setUpdateRate(int value)            { state().updateRate.value = value;         state().updateRate.explicitSet = true;         applyAll(); }
void setPacketSize(int value)            { state().packetSize.value = value;         state().packetSize.explicitSet = true;         applyAll(); }
void setGhostsPerPacket(int value)       { state().ghostsPerPacket.value = value;    state().ghostsPerPacket.explicitSet = true;    applyAll(); }
void setMaxGhosts(int value)             { state().maxGhosts.value = value;          state().maxGhosts.explicitSet = true;          applyAll(); }
void setScopeBudget(int value)           { state().scopeBudget.value = value;        state().scopeBudget.explicitSet = true;        applyAll(); }
void setViewDistanceMargin(float value)  { state().viewDistanceMargin.value = value; state().viewDistanceMargin.explicitSet = true; applyAll(); }
void setHighResTimer(bool on)            { state().highResTimer.value = on;          state().highResTimer.explicitSet = true;       applyAll(); }
void setExplosionLatencyCompSoldiers(bool on) { state().explosionSoldiers.value = on; state().explosionSoldiers.explicitSet = true; applyAll(); }
void setBotInputIndex(bool on)           { state().botInputIndex.value = on;         state().botInputIndex.explicitSet = true;      applyAll(); }
void setHitConfirmDetails(bool on)       { state().hitConfirmDetails.value = on;     state().hitConfirmDetails.explicitSet = true;  applyAll(); }
void setHitDetailsToOthers(bool on)      { state().hitDetailsToOthers.value = on;    state().hitDetailsToOthers.explicitSet = true; applyAll(); }
void setRealShots(bool on)               { state().realShots.value = on;             state().realShots.explicitSet = true;          applyAll(); }
void setRealShotsRange(float metres)     { state().realShotsRange = metres < 0.0f ? 0.0f : metres; }
void setInterpMin(int milliseconds)      { state().interpMin.value = milliseconds;   state().interpMin.explicitSet = true;          applyAll(); }
void setLatencyCompExtra(float seconds)  { state().latencyCompExtra.value = seconds; state().latencyCompExtra.explicitSet = true;   applyAll(); }
void setLatencyCompExtraBase(float seconds)    { state().latencyCompExtraBase = seconds;    applyAll(); }
void setLatencyCompExtraPerTick(float seconds) { state().latencyCompExtraPerTick = seconds; applyAll(); }

void setLatencyCompMax(float seconds)
{
    state().latencyMaxExplicit = true;
    Vars::set("phy-latencyComp-max", floatText(seconds));
}

void setLatencyCompPingFactor(float factor)
{
    state().pingFactorExplicit = true;
    Vars::set("phy-latencyComp-pingFactor", floatText(factor));
}

int   scopeBudgetSetting()        { return pick(state().scopeBudget, 20, 0); }
float viewDistanceMarginSetting() { return pick(state().viewDistanceMargin, 0.0f, 0.0f); }
bool  highResTimerSetting()       { return pick(state().highResTimer, false, true); }
bool  highResTimerActive()        { return state().timerActive; }
float limiterSpinMs()             { return state().limiterSpinMs; }
float limiterSpinSeconds()        { return state().limiterSpinMs * 0.001f; }
void  setLimiterSpinMs(float milliseconds)
{
    state().limiterSpinMs = milliseconds < 0.0f ? 0.0f : (milliseconds > 10.0f ? 10.0f : milliseconds);
}
float latencyCompMax()            { return Vars::queryFloat("phy-latencyComp-max"); }
float latencyCompPingFactor()     { return Vars::queryFloat("phy-latencyComp-pingFactor"); }

void init(GameServer* server)
{
    state().server = server;
    pressure().clear();

    const std::string file =
        settings->stringGet(std::string("GSModDirectory"), std::string("mods/bf2"))
        + "/settings/openbf2-serversettings.con";
    if (io::fileManager->fileExists(file))
    {
        const bool useRelative = io::mainConsole->getUseRelativePaths();
        io::mainConsole->setUseRelativePaths(false);
        std::string out;
        io::mainConsole->runFullAccess(file, "", "", "", "", "", "", "", "", out);
        io::mainConsole->setUseRelativePaths(useRelative);
        report("loaded " + file);
    }
    report(std::string("netProfile ") + profileName());
    // [CHOSEN, not recovered] The tick rate is fixed from here on: the settings file above was its
    // only chance to change it, before the first map loads.
    state().tickRateLocked = true;
    report("tickRate " + std::to_string(tickrate::ticksPerSecond()) + " Hz (fixed until restart)");
    applyAll();
    {
        const Setting<float>& extra = state().latencyCompExtra;
        const bool automatic = extra.explicitSet ? extra.value < 0.0f : state().profile == PROFILE_OPENBF2;
        report("latencyCompExtra " + floatText(latencyCompExtra()) + " s"
               + (automatic ? " (auto: " + floatText(state().latencyCompExtraBase) + " + "
                                  + floatText(state().latencyCompExtraPerTick) + " x 30/"
                                  + std::to_string(tickrate::ticksPerSecond()) + ")"
                            : std::string(" (set)")));
    }
}

void shutdown()
{
    state().server = 0;
#if DEDICATED && defined(_WIN32)
    if (state().timerActive)
    {
        timeEndPeriod(1);
        state().timerActive = false;
    }
#endif
}

void applyToConnection(ClientConnection* connection, int connectionId)
{
    if (!connection || connectionId == 129)                      // the demo recorder keeps its own
        return;
    if (updateRate() > 0)
        connection->m_dword14 = updateRate();
    if (packetSize() > 0)
        connection->m_packetSizeOverride = packetSize();
    if (connection->m_ghostManager)
    {
        connection->m_ghostManager->m_capacity = ghostsPerPacket();
        connection->m_ghostManager->m_ghostIdLimit = static_cast<unsigned int>(maxGhosts());
    }
}

float ghostRangeFactor(int connectionId, const GhostManager* ghosts)
{
    std::map<int, GhostPressure>::iterator it = pressure().find(connectionId);
    if (it == pressure().end())
    {
        GhostPressure fresh = { 1.0f, false, -1000.0 };
        it = pressure().insert(std::make_pair(connectionId, fresh)).first;
    }
    GhostPressure& p = it->second;
    if (!ghosts)
        return p.rangeFactor;

    const int used  = ghosts->m_ghostIdsInUse;
    const int limit = static_cast<int>(ghosts->m_ghostIdLimit);

    if (used >= limit * 80 / 100 && !p.warned80)
    {
        p.warned80 = true;
        std::ostringstream text;
        text << "connection " << connectionId << " uses " << used << " of " << limit
             << " ghost ids (80 %)";
        report(text.str());
    }
    else if (used < limit * 75 / 100)
    {
        p.warned80 = false;
    }

    if (used >= limit * 95 / 100)
    {
        // Shrink the scope range so the farthest objects drop out first.
        p.rangeFactor = p.rangeFactor * 0.9f < 0.25f ? 0.25f : p.rangeFactor * 0.9f;
        const double now = g_system ? g_system->getWallClockTime() : 0.0;
        if (now - p.lastDegradeLog >= 10.0)
        {
            p.lastDegradeLog = now;
            std::ostringstream text;
            text << "connection " << connectionId << " is out of ghost ids (" << used << " of "
                 << limit << "): scope range reduced to "
                 << static_cast<int>(p.rangeFactor * 100.0f + 0.5f) << " %";
            report(text.str());
        }
    }
    else if (used < limit * 85 / 100 && p.rangeFactor < 1.0f)
    {
        p.rangeFactor = p.rangeFactor * 1.05f > 1.0f ? 1.0f : p.rangeFactor * 1.05f;
    }
    return p.rangeFactor;
}

} // namespace net_tuning

#if DEDICATED

// The openbf2.sv.* console members. They join the existing openbf2 object (registered by
// ModuleBF2::init from the "openbf2.console" list) as dotted members, like openbf2.addModDll.
namespace {
const char* const kNetTuningConsoleTag = "openbf2.console";

void setFirstFrameKickRestored(bool on)
{
    recoil_settings::serverValue() = on;
    openbf2_channel::serverRecoilSettingsChanged();   // connected OpenBF2 clients follow at once
}

// [CHOSEN, not recovered] openbf2.sv.deviation.* (Core/DeviationVisibleSettings.h).
void setDeviationVisible(bool on)
{
    deviation_visible::serverValue().visible = on;
    openbf2_channel::serverDeviationSettingsChanged();
}
void setDeviationHoldRemovesAll(bool on)
{
    deviation_visible::serverValue().holdRemovesAll = on;
    openbf2_channel::serverDeviationSettingsChanged();
}
void setDeviationMaxSway(float degrees)
{
    deviation_visible::serverValue().maxSway =
        deviation_visible::clampValue(degrees, deviation_visible::kLargestSway);
    openbf2_channel::serverDeviationSettingsChanged();
}
void setDeviationSwayScale(float scale)
{
    deviation_visible::serverValue().swayScale =
        deviation_visible::clampValue(scale, deviation_visible::kLargestScale);
    openbf2_channel::serverDeviationSettingsChanged();
}
void setDeviationKickSmooth(float seconds)
{
    deviation_visible::serverValue().kickSmooth =
        deviation_visible::clampValue(seconds, deviation_visible::kLargestSmooth);
    openbf2_channel::serverDeviationSettingsChanged();
}
void setDeviationRatio(float ratio)
{
    // Whole hundredths: the value goes to the clients as one byte, and both sides must draw the same spread.
    const float clamped = deviation_visible::clampValue(ratio, 1.0f);
    deviation_visible::serverValue().ratio = static_cast<float>(static_cast<int>(clamped * 100.0f + 0.5f)) * 0.01f;
    openbf2_channel::serverDeviationSettingsChanged();
}
void setDeviationKickScale(float scale)
{
    deviation_visible::serverValue().kickScale =
        deviation_visible::clampValue(scale, deviation_visible::kLargestScale);
    openbf2_channel::serverDeviationSettingsChanged();
}

// [CHOSEN, not recovered] openbf2.sv.weapon.preset still|truefreeaim|default: the server part of the two
// weapon handling presets. It writes the values above and the first-frame kick; a single command typed
// afterwards changes one of them. It does not touch the clients' view (openbf2.weapon.preset).
std::string& weaponPresetName()
{
    static std::string name = "default";
    return name;
}
std::string weaponPresetGet() { return weaponPresetName(); }
void weaponPresetSet(const std::string& name)
{
    deviation_visible::Values values = deviation_visible::defaults();
    if (name == "still" || name == "truefreeaim")
        values.visible = true;          // no random cone: bullets go where the weapon points
    else if (name != "default")
    {
        if (io::mainConsole)
            io::mainConsole->output("openbf2.sv.weapon.preset: still, truefreeaim or default");
        return;
    }
    weaponPresetName() = name;
    deviation_visible::serverValue() = values;
    openbf2_channel::serverDeviationSettingsChanged();
    setFirstFrameKickRestored(false);
}

std::string netProfileGet() { return net_tuning::profileName(); }
void netProfileSet(const std::string& name)
{
    const std::string error = net_tuning::setProfile(name);
    if (!error.empty() && io::mainConsole)
        io::mainConsole->output(error);
}
} // namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.netProfile", std::string, true, netProfileGet(),
                              netProfileSet, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.netUpdateRate", int, true, net_tuning::updateRate(),
                              net_tuning::setUpdateRate, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.netPacketSize", int, true, net_tuning::packetSize(),
                              net_tuning::setPacketSize, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.netGhostsPerPacket", int, true, net_tuning::ghostsPerPacket(),
                              net_tuning::setGhostsPerPacket, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.netMaxGhosts", int, true, net_tuning::maxGhosts(),
                              net_tuning::setMaxGhosts, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.netScopeBudget", int, true, net_tuning::scopeBudgetSetting(),
                              net_tuning::setScopeBudget, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.netViewDistanceMargin", float, true,
                              net_tuning::viewDistanceMarginSetting(),
                              net_tuning::setViewDistanceMargin, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.highResTimer", bool, true, net_tuning::highResTimerSetting(),
                              net_tuning::setHighResTimer, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.explosionLatencyCompSoldiers", bool, true,
                              net_tuning::explosionLatencyCompSoldiers(),
                              net_tuning::setExplosionLatencyCompSoldiers, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.botInputIndex", bool, true, net_tuning::botInputIndex(),
                              net_tuning::setBotInputIndex, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.hitConfirmDetails", bool, true, net_tuning::hitConfirmDetails(),
                              net_tuning::setHitConfirmDetails, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.interpMin", int, true, net_tuning::interpMin(),
                              net_tuning::setInterpMin, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.hitDetailsToOthers", bool, true, net_tuning::hitDetailsToOthers(),
                              net_tuning::setHitDetailsToOthers, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.realShots", bool, true, net_tuning::realShots(),
                              net_tuning::setRealShots, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.realShotsRange", float, true, net_tuning::realShotsRange(),
                              net_tuning::setRealShotsRange, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.latencyCompMax", float, true, net_tuning::latencyCompMax(),
                              net_tuning::setLatencyCompMax, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.latencyCompPingFactor", float, true,
                              net_tuning::latencyCompPingFactor(),
                              net_tuning::setLatencyCompPingFactor, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.latencyCompExtra", float, true, net_tuning::latencyCompExtra(),
                              net_tuning::setLatencyCompExtra, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.limiterSpinMs", float, true, net_tuning::limiterSpinMs(),
                              net_tuning::setLimiterSpinMs, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.latencyCompExtraBase", float, true, net_tuning::latencyCompExtraBase(),
                              net_tuning::setLatencyCompExtraBase, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.latencyCompExtraPerTick", float, true,
                              net_tuning::latencyCompExtraPerTick(),
                              net_tuning::setLatencyCompExtraPerTick, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.tickRate", int, true, net_tuning::tickRate(),
                              net_tuning::setTickRate, kNetTuningConsoleTag)
// openbf2.sv.recoil.firstFrameKickRestored <0|1> - [CHOSEN, not recovered] Core/RecoilSettings.h.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.recoil.firstFrameKickRestored", bool, true, recoil_settings::serverValue(),
                              setFirstFrameKickRestored, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.deviation.visible", bool, true, deviation_visible::serverValue().visible,
                              setDeviationVisible, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.deviation.maxSway", float, true, deviation_visible::serverValue().maxSway,
                              setDeviationMaxSway, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.deviation.holdRemovesAll", bool, true,
                              deviation_visible::serverValue().holdRemovesAll,
                              setDeviationHoldRemovesAll, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.deviation.swayScale", float, true,
                              deviation_visible::serverValue().swayScale,
                              setDeviationSwayScale, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.deviation.kickScale", float, true,
                              deviation_visible::serverValue().kickScale,
                              setDeviationKickScale, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.deviation.kickSmooth", float, true,
                              deviation_visible::serverValue().kickSmooth,
                              setDeviationKickSmooth, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.deviation.toRecoilRatio", float, true,
                              deviation_visible::serverValue().ratio,
                              setDeviationRatio, kNetTuningConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.weapon.preset", std::string, true, weaponPresetGet(),
                              weaponPresetSet, kNetTuningConsoleTag)

#endif // DEDICATED

} // namespace hfe
} // namespace dice
