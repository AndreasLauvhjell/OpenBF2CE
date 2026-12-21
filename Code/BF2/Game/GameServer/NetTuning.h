// [CHOSEN, not recovered] OpenBF2 server network settings (openbf2.sv.*). None of this exists in
// retail Battlefield 2. Every value stays inside what an unmodified retail client accepts, so retail
// clients can still join and play; only the server changes how often and how much it sends, how it
// scopes objects and how it compensates latency.
//
// Settings come from mods/<mod>/settings/openbf2-serversettings.con (run at server init, after
// ServerSettings.con) and can be changed live in the server console or over rcon; a live change is
// applied to every connected client. openbf2.sv.netProfile picks a preset; a setting written
// explicitly overrides its preset value whatever the order of the lines.
//
//   setting                        retail   openbf2
//   netProfile                     retail   openbf2
//   netUpdateRate (packets/s)      table    30        server -> client rate
//   netPacketSize (bytes)          table    1400      clamped to 1458 (one datagram)
//   netGhostsPerPacket             40       255       255 is the wire field's limit
//   netMaxGhosts                   1023     4096      ghosts per client (server-side ids only)
//   netScopeBudget                 20       0         0 = ceil(clients / 3) + 8 per frame
//   netViewDistanceMargin (%)      0        0         added to the GSViewDistance scope range
//   highResTimer                   0        1         timeBeginPeriod(1), Windows dedicated only
//   explosionLatencyCompSoldiers   0        1         rewound soldier positions for explosions
//   botInputIndex                  0        1         bots use the server tick as input index
//   hitConfirmDetails              0        1         hit details to the shooter (extension channel)
//   interpMin (ms)                 0        0         lowest client interpolation time a rewind uses; 0..300
//   hitDetailsToOthers                0        1         hit details to every other OpenBF2 client too
//                                                     (needs hitConfirmDetails)
//   realShots                      0        1         other shooters' projectiles as the server
//                                                     launched them (extension channel)
//   realShotsRange (m)             1000     1000      0 = any distance
//   latencyCompMax (s)             0.3      0.3
//   latencyCompPingFactor          0.5      0         x ping in the rewind; see applyLatencyPreset
//   latencyCompExtra (s)           0        auto      added to a remote player's rewind before the
//                                                     latencyCompMax cap; 0..0.1, live changeable;
//                                                     -1 = auto: base + perTick x 30 / tickRate
//   latencyCompExtraBase (s)       0.006    0.006     the auto value's fixed part
//   latencyCompExtraPerTick (s)    0.016    0.016     the auto value's part at 30 Hz, scaled 30/rate
//                                                     (auto = 0.022 at 30, 0.014 at 60, 0.010 at 120)
// latencyCompMax and latencyCompPingFactor are aliases of the retail cvars phy-latencyComp-max and
// phy-latencyComp-pingFactor: same storage, last write wins. A preset writes them only when its
// profile is applied and the alias was not set explicitly.
#ifndef GAME_GAMESERVER_NETTUNING_H
#define GAME_GAMESERVER_NETTUNING_H

#include <string>

namespace dice {
namespace hfe {

class GameServer;
class ClientConnection;
class GhostManager;

namespace net_tuning {

enum Profile
{
    PROFILE_RETAIL  = 0,
    PROFILE_OPENBF2 = 1
};

// The largest game payload SWConnection::addPacketToSendBuffer accepts (n + 14 <= 1472).
const int kMaxPayloadBytes = 1458;
// The shipped per-connection staging stream and ghost capacity.
const int kRetailStreamBytes = 1024;
const int kRetailGhostsPerPacket = 40;
// Ghost ids per connection (GhostManager::assignGhostId hands out 0..1022).
const int kGhostIdCount = 1023;
// The largest latencyCompExtra, in seconds (three server ticks).
const float kMaxLatencyCompExtra = 0.1f;
// The largest interpMin, in milliseconds (the openbf2 latencyCompMax).
const int kMaxInterpMin = 300;

Profile     profile();
const char* profileName();

// Effective values. A value of 0 for updateRate / packetSize means "keep the connection-type table".
int   updateRate();
int   packetSize();
int   ghostsPerPacket();
int   maxGhosts();
int   scopePassesPerFrame(int connectionCount);
float viewDistanceScale();
bool  explosionLatencyCompSoldiers();
bool  botInputIndex();
// openbf2.sv.hitConfirmDetails (retail profile off, openbf2 on): send the shooter the details of
// each counted projectile hit on a soldier over the OpenBF2 extension channel
// (Game/Common/OpenBF2Channel.h), only to clients whose handshake announced them.
bool  hitConfirmDetails();
// openbf2.sv.hitDetailsToOthers (retail profile off, openbf2 on; only with hitConfirmDetails): also send
// the hit details the shooter gets (counted hits and hits on teammates) to every other client that
// announced CAP_OTHERS_HIT_DETAILS, the victim included, so their blood and flinch for other shooters'
// hits follow the server instead of their own projectile simulation. While on, the welcome announces
// CAP_OTHERS_HIT_DETAILS.
bool  hitDetailsToOthers();
// openbf2.sv.realShots (retail profile off, openbf2 on): every non-networked projectile a shooter
// launches is also sent, with the server's position and velocity after its deviation, to every other
// client that announced CAP_REAL_SHOTS and whose player is within openbf2.sv.realShotsRange metres
// (0 = any distance). Those clients launch these instead of their own copies of other shooters' fire,
// so tracers go where the server's bullets go. While on, the welcome announces CAP_REAL_SHOTS.
bool  realShots();
float realShotsRange();
int   interpMin();
float latencyCompExtra();
float latencyCompExtraBase();
float latencyCompExtraPerTick();

// The staging-stream size a server connection should have under the current settings.
int   streamBytes();

// Called by the console bindings. Each marks the setting explicit and re-applies everything.
std::string setProfile(const std::string& name);
void setUpdateRate(int value);
void setPacketSize(int value);
void setGhostsPerPacket(int value);
void setMaxGhosts(int value);
void setScopeBudget(int value);
void setViewDistanceMargin(float percent);
void setHighResTimer(bool on);
void setExplosionLatencyCompSoldiers(bool on);
void setBotInputIndex(bool on);
void setHitConfirmDetails(bool on);
void setInterpMin(int milliseconds);
void setHitDetailsToOthers(bool on);
void setRealShots(bool on);
void setRealShotsRange(float metres);
void setLatencyCompMax(float seconds);
void setLatencyCompPingFactor(float factor);
void setLatencyCompExtra(float seconds);
void setLatencyCompExtraBase(float seconds);
void setLatencyCompExtraPerTick(float seconds);

// openbf2.sv.tickRate (30, 60, 120, 240 or 480; default 30): [CHOSEN, not recovered] the simulation tick rate
// (Core/SimulationTickRate.h). 60 and 120 are enough. 240 needs a fast server CPU; 480 needs a very powerful PC
// and an optimized (/O2) server build, and is not recommended. Only the settings file run by init can set it; later sets are logged
// and ignored. Clients without the OpenBF2 connect marker are refused when it is not 30.
int  tickRate();
void setTickRate(int ticksPerSecond);

int   scopeBudgetSetting();
float viewDistanceMarginSetting();
bool  highResTimerSetting();

// [CHOSEN, not recovered] The dedicated frame limiter with the 1 ms timer (see BF2Engine::mainLoop):
// true once highResTimer has set the timer resolution; the spin margin before each tick deadline in
// seconds (openbf2.sv.limiterSpinMs, default 1 ms, 0..10).
bool  highResTimerActive();
float limiterSpinSeconds();
float limiterSpinMs();
void  setLimiterSpinMs(float milliseconds);
float latencyCompMax();
float latencyCompPingFactor();

// [CHOSEN, not recovered] Called by the dedicated main loop with the ticks it just simulated; logs a
// warning when the measured tick rate stays below openbf2.sv.tickRate (see NetTuning.cpp).
void noteSimulationTicks(int ticks);

// Server lifecycle. init runs the settings file and applies the result; shutdown releases the timer.
void init(GameServer* server);
void shutdown();

// Applies rate, packet size and ghost capacity to one connection (called by setConnectionType).
void applyToConnection(ClientConnection* connection, int connectionId);

// Ghost-id pressure for one connection: the scope-range factor (1 = full range) after this pass.
float ghostRangeFactor(int connectionId, const GhostManager* ghosts);

} // namespace net_tuning
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_NETTUNING_H
