// [CHOSEN, not recovered] OpenBF2 server network settings (openbf2.sv.*). See NetTuning.h for the
// settings table. This translation unit holds the setting state, the presets, the settings-file
// load, the Windows timer resolution and, in the dedicated image, the console bindings.

#include "NetTuning.h"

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

#if DEDICATED && defined(_WIN32)
// The multimedia timer API, declared here so <windows.h> is not pulled into this TU.
extern "C" __declspec(dllimport) unsigned int __stdcall timeBeginPeriod(unsigned int period);
extern "C" __declspec(dllimport) unsigned int __stdcall timeEndPeriod(unsigned int period);
#  if defined(_MSC_VER)
#    pragma comment(lib, "winmm.lib")
#  endif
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
    Setting<bool>   hitDetailsToOthers;
    Setting<bool>   realShots;
    float           realShotsRange;            // m, 0 = any distance
    bool            latencyMaxExplicit;
    bool            pingFactorExplicit;
    bool            timerActive;
    GameServer*     server;

    State()
        : profile(PROFILE_RETAIL)
        , latencyMaxExplicit(false)
        , pingFactorExplicit(false)
        , timerActive(false)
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
        hitDetailsToOthers.value = false;   hitDetailsToOthers.explicitSet = false;
        realShots.value = false;         realShots.explicitSet = false;
        realShotsRange = 1000.0f;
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

// The Windows timer resolution follows highResTimer. Elsewhere it is a no-op.
void applyTimer()
{
    const bool wanted = pick(state().highResTimer, false, true);
#if DEDICATED && defined(_WIN32)
    if (wanted && !state().timerActive)
    {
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
        // round trip. With 0 and latencyCompExtra 0.021-0.022 the hitbox stays on the drawn model at all
        // three pings (median within 2 ms). Measured 2026-11-11.
        Vars::set("phy-latencyComp-pingFactor", state().profile == PROFILE_OPENBF2 ? "0" : "0.5");
    }
}

// Publishes latencyCompExtra and interpMin to LatencyCompensation::getLatency (read on every rewind).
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
    const int value = pick(state().updateRate, 0, 30);
    return value <= 0 ? 0 : clampInt(value, 1, 30);               // the server ticks at 30 Hz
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
bool hitDetailsToOthers()              { return pick(state().hitDetailsToOthers, false, true); }
bool realShots()                    { return pick(state().realShots, false, true); }
float realShotsRange()              { return state().realShotsRange; }

float latencyCompExtra()
{
    // openbf2: 22 ms, the measured zero point of the error against the DRAWN (frame-interpolated)
    // model: the vanilla rounds give 21.6 ms at 0 ping, and 0.021 left the median about 1 ms ahead
    // at every ping from 0 to 150 ms (2026-11-11 and 2026-11-12 rounds).
    const float value = pick(state().latencyCompExtra, 0.0f, 0.022f);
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
void setHitDetailsToOthers(bool on)         { state().hitDetailsToOthers.value = on;       state().hitDetailsToOthers.explicitSet = true;    applyAll(); }
void setRealShots(bool on)               { state().realShots.value = on;             state().realShots.explicitSet = true;          applyAll(); }
void setRealShotsRange(float metres)     { state().realShotsRange = metres < 0.0f ? 0.0f : metres; }
void setLatencyCompExtra(float seconds)  { state().latencyCompExtra.value = seconds; state().latencyCompExtra.explicitSet = true;   applyAll(); }
void setInterpMin(int milliseconds)      { state().interpMin.value = milliseconds;   state().interpMin.explicitSet = true;          applyAll(); }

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
    applyAll();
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
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.interpMin", int, true, net_tuning::interpMin(),
                              net_tuning::setInterpMin, kNetTuningConsoleTag)

#endif // DEDICATED

} // namespace hfe
} // namespace dice
