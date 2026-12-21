// [CHOSEN, not recovered] The OpenBF2 extension channel (handshake, hit details, real shots, finer axis steps,
// kill feed, fly-by, suppression and the test-build settings messages). See OpenBF2Channel.h.

#include "OpenBF2Channel.h"

#include "GameEvent.h"
#include "../IGame.h"
#include "../GameServer/NetTuning.h"                   // openbf2.sv.hitConfirmDetails -> CAP_HIT_DETAILS
#include "../Main/PendingHitEffects.h"                 // the client's use of MSG_HIT_DETAILS
#include "../../Core/ConsoleObjectMacro.h"
#include "../GameServer/KillfeedPolicy.h"              // [CHOSEN, not recovered] openbf2.sv.killfeed.*
#include "../GameServer/ParachuteSettings.h"           // [CHOSEN, not recovered] openbf2.sv.parachute.*
#include "../Objects/Game/Parachute.h"                 // clientSetParachuteCanopy
#include "../../Core/EventManager.h"
#include "../../Core/SimulationTickRate.h"             // the lead of the finer axis steps
#include "../../Core/System.h"                         // the welcome timeout clock
#include "../Objects/IPlayer.h"                        // sendRealShot: the viewer's position
#include "../IGameLogic.h"                             // clientReceivesRealShots: pure client only
#include "../Objects/IObject.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../Objects/Projectiles/RicochetSettings.h"   // [CHOSEN, not recovered] openbf2.sv.ricochet.*
#include "../../Physics/FlyBySettings.h"               // [CHOSEN, not recovered] openbf2.sv.flyBy.radius
#include "../../Animation/BoneAnimation/RagDollSettings.h"   // [CHOSEN, not recovered] openbf2.sv.ragdoll.*
#include "../../Core/TempRagdollLog.h"                 // [TEMP] BF2_LOG_RAGDOLL
#include "../GameServer/CovertReloadPolicy.h"          // [CHOSEN, not recovered] openbf2.sv.covertreloadshout*
#include "../../Core/RecoilSettings.h"                  // [CHOSEN, not recovered] openbf2.sv.recoil.*
#include "../../Core/DeviationVisibleSettings.h"        // [CHOSEN, not recovered] openbf2.sv.deviation.*
#include "../../Core/TempDeviationLog.h"                // [TEMP] BF2_LOG_DEVIATION
#include "../Objects/Weapons/FireComponents/FireRateOverrides.h"   // [CHOSEN, not recovered] openbf2.sv.fireRate

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <vector>

namespace dice {
namespace hfe {
namespace openbf2_channel {

// The payloads must fit PostRemoteEvent's 52-byte buffer; the layouts are the wire format.
static_assert(sizeof(Handshake) == 12, "Handshake is a 12-byte wire payload");
static_assert(sizeof(HitDetails) == 0x34, "HitDetails is the 52-byte PostRemoteEvent payload");
static_assert(sizeof(RealShot) == 32, "RealShot is a 32-byte wire payload");
static_assert(sizeof(FineAxisFrom) == 8, "FineAxisFrom is an 8-byte wire payload");
static_assert(sizeof(KillDistance) == 8, "KillDistance is an 8-byte wire payload");
static_assert(sizeof(KillVehicle) == 8, "KillVehicle is an 8-byte wire payload");
static_assert(sizeof(KillExplosion) == 8, "KillExplosion is an 8-byte wire payload");
static_assert(sizeof(KillfeedPolicyMessage) == 16, "KillfeedPolicyMessage is a 16-byte wire payload");
static_assert(sizeof(VehicleDestroyed) == 12, "VehicleDestroyed is a 12-byte wire payload");
static_assert(sizeof(ParachuteCanopy) == 4, "ParachuteCanopy is a 4-byte wire payload");
static_assert(sizeof(SuppressionMessage) == 20, "SuppressionMessage is a 20-byte wire payload");
static_assert(sizeof(ParachuteSettingsMessage) == 8, "ParachuteSettingsMessage is an 8-byte wire payload");
static_assert(sizeof(RicochetSettingsMessage) == 8, "RicochetSettingsMessage is an 8-byte wire payload");
static_assert(sizeof(FlyBySettingsMessage) == 4, "FlyBySettingsMessage is a 4-byte wire payload");
static_assert(sizeof(RicochetSurfacesMessage) == 52, "RicochetSurfacesMessage is a 52-byte wire payload");
static_assert(sizeof(RagdollSettingsMessage) == 8, "RagdollSettingsMessage is an 8-byte wire payload");
static_assert(sizeof(CovertReloadSettingsMessage) == 8, "CovertReloadSettingsMessage is an 8-byte wire payload");
static_assert(sizeof(RecoilSettingsMessage) == 4, "RecoilSettingsMessage is a 4-byte wire payload");
static_assert(sizeof(DeviationVisibleSettingsMessage) == 20,
              "DeviationVisibleSettingsMessage is a 20-byte wire payload");
static_assert(sizeof(FireRateSetMessage) == 52, "FireRateSetMessage is a 52-byte wire payload");
static_assert(sizeof(FireRateModeMessage) == 8, "FireRateModeMessage is an 8-byte wire payload");
static_assert(anim::ragdoll_settings::SW_COUNT <= 32, "the ragdoll switches are 32 bits on the wire");

namespace {

// openbf2.fineMouse (client) and openbf2.sv.fineMouse (server). Fine steps need both, so the server
// has the last word. Both are on by default. The environment variable OPENBF2_FINE_MOUSE=0 turns
// them off at the start of the client or the server.
bool fineAxisAtStart()
{
    const char* const text = std::getenv("OPENBF2_FINE_MOUSE");
    return !text || std::strcmp(text, "0") != 0;
}

bool g_fineAxisClient = fineAxisAtStart();
bool g_fineAxisServer = fineAxisAtStart();

// The step size announced from an input index on; before that index it is the other one. Both sides
// hold this and apply ruleFine, so they agree on every action.
struct FineRule
{
    bool fine;
    int  firstIndex;
};

const FineRule kRetailRule = { false, INT_MIN };

bool ruleFine(const FineRule& rule, int inputIndex)
{
    return inputIndex >= rule.firstIndex ? rule.fine : !rule.fine;
}

// Input indices between the announcement and the switch: 3 s, so the reliable message reaches the
// server before the first action it applies to.
int fineAxisLeadIndices()
{
    return tickrate::scaledRetailTicks(90);
}

// Reads a handshake from a received 52-byte event buffer. False for a foreign layout.
bool readHandshake(const void* payload, Handshake& out)
{
    if (!payload)
        return false;
    std::memcpy(&out, payload, sizeof(out));
    return out.version == kHandshakeVersion && out.magic == kMagic;
}

void sendHandshake(unsigned int connectionId, MessageType type, unsigned int capabilities, bool toServer)
{
    if (!game)
        return;
    Handshake message;
    message.version         = kHandshakeVersion;
    message.protocolVersion = kProtocolVersion;
    message.reserved        = 0;
    message.magic           = kMagic;
    message.capabilities    = capabilities;
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, static_cast<unsigned int>(type), false,
                                                       &message, sizeof(message), 0.0f);
    if (toServer)
        game->sendGameEvent(0xFFFFFFFFu, event);        // a client has the one server connection
    else
        game->sendGameEventIfConnected(connectionId, event);
}

// ---- Server state ----

struct Peer
{
    unsigned int protocolVersion;
    unsigned int capabilities;           // what the client announced
    unsigned int announcedCapabilities;  // what the last welcome to it said
    FineRule     fineRule;
};

std::map<int, Peer>& peers()
{
    static std::map<int, Peer> value;
    return value;
}

// Destroyed vehicles waiting for the end of the simulation step.
std::vector<VehicleDestroyed>& queuedVehicleDestroyed()
{
    static std::vector<VehicleDestroyed> value;
    return value;
}

void sendKillfeedPolicy(int connectionId);
void sendParachuteSettings(int connectionId);
void sendRicochetSettings(int connectionId);
void sendFlyBySettings(int connectionId);
void sendRicochetSurfaces(int connectionId);
void sendRagdollSettings(int connectionId);
void sendCovertReloadSettings(int connectionId);
void sendRecoilSettings(int connectionId);
void sendDeviationSettings(int connectionId);

void serverHandleHello(int connectionId, const void* payload)
{
    Handshake hello;
    if (connectionId < 0 || !readHandshake(payload, hello))
        return;                                       // malformed or foreign: ignored
    Peer peer;
    peer.protocolVersion       = hello.protocolVersion;
    peer.capabilities          = hello.capabilities;
    peer.announcedCapabilities = serverCapabilities();
    peer.fineRule              = kRetailRule;
    peers()[connectionId] = peer;
    sendHandshake(static_cast<unsigned int>(connectionId), MSG_WELCOME, peer.announcedCapabilities, false);
    sendKillfeedPolicy(connectionId);   // [CHOSEN, not recovered] right after the welcome
    sendParachuteSettings(connectionId);
    sendRicochetSettings(connectionId);
    sendFlyBySettings(connectionId);
    sendRicochetSurfaces(connectionId);
    sendRagdollSettings(connectionId);
    sendCovertReloadSettings(connectionId);
    sendRecoilSettings(connectionId);
    sendDeviationSettings(connectionId);
    firerateoverrides::serverSendAll(connectionId);
}

void sendRagdollSettings(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_RAGDOLL_SETTINGS))
        return;
    RagdollSettingsMessage message;
    message.version  = kRagdollSettingsVersion;
    std::memset(message.reserved, 0, sizeof(message.reserved));
    message.switches = anim::ragdoll_settings::localMask();
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_RAGDOLL_SETTINGS, false, &message,
                                                       sizeof(message), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

// [CHOSEN, not recovered] Sends the visible deviation values to one CAP_DEVIATION_VISIBLE connection.
void sendDeviationSettings(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_DEVIATION_VISIBLE))
        return;
    const deviation_visible::Values& values = deviation_visible::serverValue();
    DeviationVisibleSettingsMessage message;
    message.version        = kDeviationVisibleSettingsVersion;
    message.visible        = values.visible ? 1 : 0;
    message.holdRemovesAll = values.holdRemovesAll ? 1 : 0;
    message.ratioPercent   = static_cast<unsigned char>(values.ratio * 100.0f + 0.5f);
    message.maxSway        = values.maxSway;
    message.swayScale      = values.swayScale;
    message.kickScale      = values.kickScale;
    message.kickSmooth     = values.kickSmooth;
    tempdeviation::line("server sends conn=%d visible=%d maxSway=%.2f swayScale=%.2f kickScale=%.2f holdRemovesAll=%d toRecoilRatio=%.2f kickSmooth=%.3f", // [TEMP]
                        connectionId, values.visible ? 1 : 0, values.maxSway, values.swayScale,
                        values.kickScale, values.holdRemovesAll ? 1 : 0, values.ratio, values.kickSmooth);
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_DEVIATION_VISIBLE_SETTINGS, false,
                                                       &message, sizeof(message), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

// [CHOSEN, not recovered] Sends the recoil switch to one CAP_RECOIL_SETTINGS connection.
void sendRecoilSettings(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_RECOIL_SETTINGS))
        return;
    RecoilSettingsMessage message;
    message.version                = kRecoilSettingsVersion;
    message.firstFrameKickRestored = recoil_settings::serverValue() ? 1 : 0;
    message.reserved[0]            = 0;
    message.reserved[1]            = 0;
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_RECOIL_SETTINGS, false, &message,
                                                       sizeof(message), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

// [CHOSEN, not recovered] Sends the covert reload shout values to one CAP_COVERT_RELOAD_SETTINGS connection.
void sendCovertReloadSettings(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_COVERT_RELOAD_SETTINGS))
        return;
    const covert_reload::CovertReloadPolicy& policy = covert_reload::covertReloadPolicy();
    CovertReloadSettingsMessage message;
    message.version        = kCovertReloadSettingsVersion;
    message.enabled        = policy.enabled ? 1 : 0;
    message.minFriendlies  = static_cast<unsigned char>(policy.minFriendlies);
    message.reserved       = 0;
    message.friendlyRadius = static_cast<unsigned short>(policy.friendlyRadius);
    message.reserved2      = 0;
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_COVERT_RELOAD_SETTINGS, false, &message,
                                                       sizeof(message), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
    covert_reload::tempLog("[covert-reload] settings sent connection=%d enabled=%d radius=%d need=%d",
                           connectionId, policy.enabled ? 1 : 0, policy.friendlyRadius,
                           policy.minFriendlies);                                    // [TEMP]
}

void sendParachuteSettings(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_PARACHUTE_SETTINGS))
        return;
    ParachuteSettingsMessage message;
    message.version        = kParachuteSettingsVersion;
    message.deathAnimation = static_cast<unsigned char>(parachute_settings::deathAnimation());
    message.stiffness      = static_cast<unsigned char>(parachute_settings::stiffness());
    message.joint          = static_cast<unsigned char>(parachute_settings::joint());
    message.headHang       = static_cast<unsigned char>(parachute_settings::headHang());
    message.armStiffness   = static_cast<unsigned char>(parachute_settings::armStiffness());
    message.legStiffness   = static_cast<unsigned char>(parachute_settings::legStiffness());
    message.reach          = static_cast<unsigned char>(parachute_settings::reach());
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_PARACHUTE_SETTINGS, false, &message,
                                                       sizeof(message), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

// Sends the server's whole surface table to one connection that announced CAP_RICOCHET_SURFACES. The first
// message clears the client's table, so an empty table is one message without entries.
void sendRicochetSurfaces(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_RICOCHET_SURFACES))
        return;
    const ricochet_settings::SurfaceTable& table = ricochet_settings::serverSurfaces();
    std::map<int, ricochet_settings::SurfaceRule>::const_iterator it = table.rules.begin();
    unsigned char flags = kRicochetSurfacesClear;
    do
    {
        RicochetSurfacesMessage message;
        std::memset(&message, 0, sizeof(message));
        message.version = kRicochetSurfacesVersion;
        message.flags   = flags;
        for (int i = 0; i < kRicochetProjectileCount; ++i)
            message.angleScale[i] = static_cast<unsigned short>(table.angleScale[i]);
        for (; it != table.rules.end() && message.count < kRicochetSurfacesPerMessage; ++it, ++message.count)
        {
            RicochetSurfaceEntry& entry = message.entries[message.count];
            entry.material       = static_cast<unsigned short>(it->first);
            entry.criticalTenths = static_cast<unsigned short>(it->second.criticalTenths);
            entry.maxChance      = static_cast<unsigned char>(it->second.maxChance);
            entry.widthTenths    = static_cast<unsigned char>(it->second.widthTenths);
        }
        PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_RICOCHET_SURFACES, false, &message,
                                                           sizeof(RicochetSurfacesMessage), 0.0f);
        game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
        flags = 0;
    } while (it != table.rules.end());
}

// Sends the server's ricochet settings to one connection that announced CAP_RICOCHET_SETTINGS.
void sendRicochetSettings(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_RICOCHET_SETTINGS))
        return;
    const ricochet_settings::Rule& rule = ricochet_settings::serverRule();     // clamped by its setters
    RicochetSettingsMessage message;
    message.version            = kRicochetSettingsVersion;
    message.baseSpeedLoss      = static_cast<unsigned char>(rule.baseSpeedLoss);
    message.speedLossPerDegree = static_cast<unsigned short>(rule.speedLossPerDegree * 100.0f + 0.5f);
    message.extraDrag          = static_cast<unsigned short>(rule.extraDrag);
    message.reserved           = 0;
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_RICOCHET_SETTINGS, false, &message,
                                                       sizeof(RicochetSettingsMessage), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

// Sends the server's fly-by radius to one connection that announced CAP_FLYBY_SETTINGS.
void sendFlyBySettings(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_FLYBY_SETTINGS))
        return;
    FlyBySettingsMessage message;
    message.version  = kFlyBySettingsVersion;
    message.radius   = static_cast<unsigned char>(flyby::serverRadius());
    message.reserved = 0;
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_FLYBY_SETTINGS, false, &message,
                                                       sizeof(FlyBySettingsMessage), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

// Sends the server's kill feed policy to one connection that announced CAP_KILLFEED_POLICY.
void sendKillfeedPolicy(int connectionId)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_KILLFEED_POLICY))
        return;
    const killfeed_policy::KillfeedPolicy& policy = killfeed_policy::killfeedPolicy();
    KillfeedPolicyMessage message;
    std::memset(&message, 0, sizeof(message));
    message.version = kKillfeedPolicyVersion;
    message.flags = static_cast<unsigned char>(
        (policy.headshotShow ? kPolicyHeadshotShow : 0) | (policy.vehicleShow ? kPolicyVehicleShow : 0) |
        (policy.distanceShow ? kPolicyDistanceShow : 0) | (policy.allowPersonalKillfeed ? kPolicyAllowPersonal : 0));
    for (int kind = 0; kind < 3; ++kind)
    {
        message.minRange[kind] = static_cast<unsigned short>(policy.minRange[kind]);
        message.maxRange[kind] = static_cast<unsigned short>(policy.maxRange[kind]);
    }
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_KILLFEED_POLICY, false, &message,
                                                       sizeof(KillfeedPolicyMessage), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

// True when a kill detail goes to this connection: everyone while the piece is shown; while it is hidden
// but personal lines are allowed (openbf2.sv.killfeed.*), only the killer, plus the victim when
// toVictim. A hidden distance never goes to the victim, so it cannot point back at a sniper.
bool killDetailRecipient(int connectionId, bool shown, unsigned int victimPlayerId, unsigned int killerPlayerId,
                         bool toVictim)
{
    if (shown)
        return true;
    if (!killfeed_policy::killfeedPolicy().allowPersonalKillfeed)
        return false;
    return static_cast<unsigned int>(connectionId) == killerPlayerId
        || (toVictim && static_cast<unsigned int>(connectionId) == victimPlayerId);
}

// The client decides what it sends, so the server follows the announcement.
void serverHandleFineAxisFrom(int connectionId, const void* payload)
{
    std::map<int, Peer>::iterator it = peers().find(connectionId);
    if (it == peers().end() || !(it->second.capabilities & CAP_FINE_AXIS) || !payload)
        return;
    FineAxisFrom message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kFineAxisVersion)
        return;
    it->second.fineRule.fine       = message.fine == 1;
    it->second.fineRule.firstIndex = message.firstIndex;
    std::fprintf(stderr, "[openbf2.sv] connection %d: %s axis steps from input %d\n", connectionId,
                 message.fine == 1 ? "fine" : "retail", message.firstIndex);
}

// The server's category 7 listener. MSG_HELLO and MSG_FINE_AXIS_FROM are meant for it; everything
// else is ignored.
class ServerListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode* node, void* userData)
    {
        if (category != kCategory || !node)
            return;
        // PostRemoteEvent::executeServer posts a RemoteEvent carrying the sender's connection id.
        const int connectionId = static_cast<RemoteEvent*>(node)->m_connectionId;
        if (id == MSG_HELLO)
            serverHandleHello(connectionId, userData);
        else if (id == MSG_FINE_AXIS_FROM)
            serverHandleFineAxisFrom(connectionId, userData);
    }
};

ServerListener& serverListener()
{
    static ServerListener value;
    return value;
}

// ---- Client state ----

struct ClientState
{
    ClientHandshakeState state;
    double       helloTime;
    unsigned int serverProtocol;
    unsigned int serverCaps;
    FineRule     fineRule;
};

ClientState& client()
{
    static ClientState value = { CLIENT_NOT_CONNECTED, 0.0, 0, 0, kRetailRule };
    return value;
}

double clientNow()
{
    return g_system ? g_system->getWallClockTime() : 0.0;
}

// The client's category 7 listener: the welcome and the kill feed messages. Unknown message types (and
// the server-bound hello) are ignored.
class ClientListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode*, void* userData)
    {
        if (category != kCategory || !userData)
            return;
        if (id == MSG_WELCOME)
            clientHandleWelcome(userData);
        else if (id == MSG_HIT_DETAILS)
            pending_hit_effects::playServerHit(*static_cast<const HitDetails*>(userData));
        else if (id == MSG_REAL_SHOT)
            pending_hit_effects::playRealShot(*static_cast<const RealShot*>(userData));
        else if (id == MSG_KILL_DISTANCE)
            clientHandleKillDistance(userData);
        else if (id == MSG_KILL_VEHICLE)
            clientHandleKillVehicle(userData);
        else if (id == MSG_KILL_EXPLOSION)
            clientHandleKillExplosion(userData);
        else if (id == MSG_KILLFEED_POLICY)
            clientHandleKillfeedPolicy(userData);
        else if (id == MSG_VEHICLE_DESTROYED)
            clientHandleVehicleDestroyed(userData);
        else if (id == MSG_PARACHUTE_CANOPY)
            clientHandleParachuteCanopy(userData);
        else if (id == MSG_SUPPRESSION)
            clientHandleSuppression(userData);
        else if (id == MSG_PARACHUTE_SETTINGS)
            clientHandleParachuteSettings(userData);
        else if (id == MSG_RICOCHET_SETTINGS)
            clientHandleRicochetSettings(userData);
        else if (id == MSG_FLYBY_SETTINGS)
            clientHandleFlyBySettings(userData);
        else if (id == MSG_RICOCHET_SURFACES)
            clientHandleRicochetSurfaces(userData);
        else if (id == MSG_RAGDOLL_SETTINGS)
            clientHandleRagdollSettings(userData);
        else if (id == MSG_COVERT_RELOAD_SETTINGS)
            clientHandleCovertReloadSettings(userData);
        else if (id == MSG_RECOIL_SETTINGS)
            clientHandleRecoilSettings(userData);
        else if (id == MSG_DEVIATION_VISIBLE_SETTINGS)
            clientHandleDeviationSettings(userData);
        else if (id == MSG_FIRERATE_SET)
            firerateoverrides::clientHandleSet(userData);
        else if (id == MSG_FIRERATE_MODE)
            firerateoverrides::clientHandleMode(userData);
    }
};

ClientListener& clientListener()
{
    static ClientListener value;
    return value;
}

// The lag-compensated transform of the most recent soldier hit.
struct RewoundHit
{
    const void* object;
    Mat4        transform;
};

RewoundHit& rewoundHit()
{
    static RewoundHit value = { 0, Mat4() };
    return value;
}

} // namespace

// ---- Server ----

void serverNoteRewoundHit(const void* soldierObject, const Mat4& transform)
{
    rewoundHit().object = soldierObject;
    rewoundHit().transform = transform;
}

const Mat4* serverRewoundHitTransform(const void* soldierObject)
{
    return soldierObject && rewoundHit().object == soldierObject ? &rewoundHit().transform : 0;
}

void serverRegisterListener()
{
    peers().clear();
    queuedVehicleDestroyed().clear();
    if (eventManager)
        eventManager->registerEventHandler(kCategory, &serverListener(), 0);
}

void serverUnregisterListener()
{
    if (eventManager)
        eventManager->unregisterEventHandler(kCategory, &serverListener());
    peers().clear();
    queuedVehicleDestroyed().clear();
}

void serverForgetConnection(int connectionId)
{
    peers().erase(connectionId);       // a queued message for it then finds no peer and is dropped
}

unsigned int serverClientCapabilities(int connectionId)
{
    std::map<int, Peer>::const_iterator it = peers().find(connectionId);
    return it == peers().end() ? 0u : it->second.capabilities;
}

unsigned int serverCapabilities()
{
    unsigned int caps = 0;
    if (net_tuning::hitConfirmDetails())
    {
        caps |= CAP_HIT_DETAILS | CAP_TEAM_HIT_DETAILS;
        if (net_tuning::hitDetailsToOthers())
            caps |= CAP_OTHERS_HIT_DETAILS;
    }
    if (net_tuning::realShots())
        caps |= CAP_REAL_SHOTS;
    caps |= CAP_PARACHUTE_CANOPY;
    caps |= CAP_SUPPRESSION;
    caps |= CAP_PARACHUTE_SETTINGS;
    caps |= CAP_RICOCHET_SETTINGS;
    if (g_fineAxisServer)
        caps |= CAP_FINE_AXIS;
    if (killfeed_policy::killfeedSendsDistance())
        caps |= CAP_KILL_DISTANCE;
    if (killfeed_policy::killfeedSendsVehicle())
        caps |= CAP_KILL_VEHICLE | CAP_VEHICLE_DESTROYED;
    if (killfeed_policy::killfeedPolicy().vehicleExplosionShow)
        caps |= CAP_KILL_EXPLOSION;
    caps |= CAP_KILLFEED_POLICY;
    caps |= CAP_FLYBY_SETTINGS;
    caps |= CAP_RICOCHET_SURFACES;
    caps |= CAP_RAGDOLL_SETTINGS;
    caps |= CAP_FIRERATE_SET | CAP_FIRERATE_MODE;
    caps |= CAP_COVERT_RELOAD_SETTINGS;
    caps |= CAP_RECOIL_SETTINGS;
    caps |= CAP_DEVIATION_VISIBLE;
    return caps;
}

void serverCapabilitiesChanged()
{
    const unsigned int caps = serverCapabilities();
    for (std::map<int, Peer>::iterator it = peers().begin(); it != peers().end(); ++it)
    {
        if (it->second.announcedCapabilities == caps)
            continue;
        it->second.announcedCapabilities = caps;
        sendHandshake(static_cast<unsigned int>(it->first), MSG_WELCOME, caps, false);
    }
}

bool clientFineAxisEnabled()
{
    return g_fineAxisClient;
}

void setClientFineAxisEnabled(bool enabled)
{
    g_fineAxisClient = enabled;            // clientFineAxis announces the change
}

bool serverFineAxisEnabled()
{
    return g_fineAxisServer;
}

void setServerFineAxisEnabled(bool enabled)
{
    if (g_fineAxisServer == enabled)
        return;
    g_fineAxisServer = enabled;
    serverCapabilitiesChanged();           // tells connected clients what the server accepts now
}

bool hostFineAxis()
{
    return g_fineAxisServer && g_fineAxisClient;
}

bool serverFineAxis(int connectionId, int inputIndex)
{
    std::map<int, Peer>::const_iterator it = peers().find(connectionId);
    return it != peers().end() && ruleFine(it->second.fineRule, inputIndex);
}

void sendHitDetails(int playerId, const HitDetails& details, bool teammate)
{
    if (!game || playerId < 0)
        return;
    const unsigned int needed = teammate ? (CAP_HIT_DETAILS | CAP_TEAM_HIT_DETAILS) : CAP_HIT_DETAILS;
    if ((serverClientCapabilities(playerId) & needed) != needed)
        return;                                       // vanilla client, bot, no handshake or older client
    HitDetails copy = details;
    copy.version = kHitDetailsVersion;
    // The payload byte count travels as one byte; the struct is exactly the 0x34-byte limit.
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_HIT_DETAILS, false, &copy,
                                                       sizeof(HitDetails), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(playerId), event);
}

void sendHitDetailsToObservers(int shooterPlayerId, const HitDetails& details)
{
    if (!game || !(serverCapabilities() & CAP_OTHERS_HIT_DETAILS))
        return;
    HitDetails copy = details;
    copy.version = kHitDetailsVersion;
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
    {
        if (it->first == shooterPlayerId || !(it->second.capabilities & CAP_OTHERS_HIT_DETAILS))
            continue;
        // One event per connection: _sendGameEvent takes its own reference and drops the caller's.
        PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_HIT_DETAILS, false, &copy,
                                                           sizeof(HitDetails), 0.0f);
        game->sendGameEventIfConnected(static_cast<unsigned int>(it->first), event);
    }
}

void sendRealShot(const RealShot& shot)
{
    if (!game || !(serverCapabilities() & CAP_REAL_SHOTS) || !world::playerManager)
        return;
    RealShot copy = shot;
    copy.version = kRealShotVersion;
    copy.reserved = 0;
    const float range = net_tuning::realShotsRange();
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
    {
        if (it->first == static_cast<int>(shot.shooterId) || !(it->second.capabilities & CAP_REAL_SHOTS))
            continue;
        if (range > 0.0f)
        {
            // On the server the connection id is the player id. A player with no soldier or vehicle
            // (dead, spectating) gets every shot: the free camera can be anywhere.
            world::IPlayer* const viewer = world::playerManager->getPlayerFromId(it->first);
            world::IObject* const body = viewer ? viewer->getVehicle() : 0;
            if (body)
            {
                const Vec3& at = body->getAbsolutePosition();
                const float dx = at.x - shot.origin[0];
                const float dy = at.y - shot.origin[1];
                const float dz = at.z - shot.origin[2];
                if (dx * dx + dy * dy + dz * dz > range * range)
                    continue;
            }
        }
        // One event per connection: _sendGameEvent takes its own reference and drops the caller's.
        PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_REAL_SHOT, false, &copy,
                                                           sizeof(RealShot), 0.0f);
        game->sendGameEventIfConnected(static_cast<unsigned int>(it->first), event);
    }
}

void serverKillfeedPolicyChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendKillfeedPolicy(it->first);
}

void sendSuppression(int connectionId, const SuppressionMessage& message)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_SUPPRESSION))
        return;
    SuppressionMessage copy = message;                 // PostRemoteEvent takes a non-const payload
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_SUPPRESSION, false, &copy,
                                                       sizeof(SuppressionMessage), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

void serverRicochetSettingsChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendRicochetSettings(it->first);
}

void serverSendExtension(int connectionId, unsigned int capability, MessageType type, const void* payload,
                         unsigned int size, int skipConnectionId)
{
    if (!game || !payload || size > 0x34)
        return;
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
    {
        if (connectionId >= 0 && it->first != connectionId)
            continue;
        if (it->first == skipConnectionId || !(it->second.capabilities & capability))
            continue;
        PostRemoteEvent* const event = new PostRemoteEvent(kCategory, type, false, const_cast<void*>(payload),
                                                           size, 0.0f);
        game->sendGameEventIfConnected(static_cast<unsigned int>(it->first), event);
    }
}

void serverFlyBySettingsChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendFlyBySettings(it->first);
}

void serverRicochetSurfacesChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendRicochetSurfaces(it->first);
}

void sendKillDistance(const KillDistance& message)
{
    if (!game)
        return;
    KillDistance copy = message;
    copy.version = kKillDistanceVersion;
    int sent = 0;
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
    {
        if (!(it->second.capabilities & CAP_KILL_DISTANCE))
            continue;                                 // an OpenBF2 client too old for this message
        if (!killDetailRecipient(it->first, killfeed_policy::killfeedPolicy().distanceShow, copy.victimPlayerId,
                                 copy.killerPlayerId, false))
            continue;                                 // [CHOSEN, not recovered] hidden: personal lines only
        // One event per connection: _sendGameEvent takes its own reference and drops the caller's.
        PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_KILL_DISTANCE, false, &copy,
                                                           sizeof(KillDistance), 0.0f);
        game->sendGameEventIfConnected(static_cast<unsigned int>(it->first), event);
        ++sent;
    }
}

void sendKillVehicle(const KillVehicle& message)
{
    if (!game)
        return;
    KillVehicle copy = message;
    copy.version = kKillVehicleVersion;
    int sent = 0;
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
    {
        if (!(it->second.capabilities & CAP_KILL_VEHICLE))
            continue;                                 // an OpenBF2 client too old for this message
        if (!killDetailRecipient(it->first, killfeed_policy::killfeedPolicy().vehicleShow, copy.victimPlayerId,
                                 copy.killerPlayerId, true))
            continue;                                 // [CHOSEN, not recovered] hidden: personal lines only
        // One event per connection: _sendGameEvent takes its own reference and drops the caller's.
        PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_KILL_VEHICLE, false, &copy,
                                                           sizeof(KillVehicle), 0.0f);
        game->sendGameEventIfConnected(static_cast<unsigned int>(it->first), event);
        ++sent;
    }
}

void sendKillExplosion(const KillExplosion& message)
{
    if (!game || !killfeed_policy::killfeedPolicy().vehicleExplosionShow)
        return;
    KillExplosion copy = message;
    copy.version  = kKillExplosionVersion;
    copy.reserved = 0;
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
    {
        if (!(it->second.capabilities & CAP_KILL_EXPLOSION))
            continue;                                 // an OpenBF2 client too old for this message
        // One event per connection: _sendGameEvent takes its own reference and drops the caller's.
        PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_KILL_EXPLOSION, false, &copy,
                                                           sizeof(KillExplosion), 0.0f);
        game->sendGameEventIfConnected(static_cast<unsigned int>(it->first), event);
    }
}

void queueVehicleDestroyed(const VehicleDestroyed& message)
{
    queuedVehicleDestroyed().push_back(message);
}

void serverSendQueuedVehicleDestroyed()
{
    std::vector<VehicleDestroyed>& queue = queuedVehicleDestroyed();
    if (queue.empty() || !game)
        return;
    const killfeed_policy::KillfeedPolicy& policy = killfeed_policy::killfeedPolicy();
    for (std::vector<VehicleDestroyed>::const_iterator it = queue.begin(); it != queue.end(); ++it)
    {
        VehicleDestroyed copy = *it;
        copy.version = kVehicleDestroyedVersion;
        const int connectionId = copy.killerPlayerId;     // the connection id is the player id
        if (!(serverClientCapabilities(connectionId) & CAP_VEHICLE_DESTROYED))
            continue;                                     // a bot, a vanilla or an older client
        // The line is a personal one: allowpersonalkillfeed shows it while the public piece is hidden.
        if (!policy.vehicleShow && !policy.allowPersonalKillfeed)
            continue;
        if (!policy.distanceShow && !policy.allowPersonalKillfeed)
        {
            copy.flags &= static_cast<unsigned char>(~kVehicleDestroyedHasDistance);
            copy.metres = 0.0f;
        }
        PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_VEHICLE_DESTROYED, false, &copy,
                                                           sizeof(VehicleDestroyed), 0.0f);
        game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
    }
    queue.clear();
}

void sendParachuteCanopy(int connectionId, unsigned short chuteNetworkId, float damageFraction)
{
    if (!game || connectionId < 0 || !(serverClientCapabilities(connectionId) & CAP_PARACHUTE_CANOPY))
        return;
    ParachuteCanopy message;
    message.version        = kParachuteCanopyVersion;
    const float clamped    = damageFraction < 0.0f ? 0.0f : (damageFraction > 1.0f ? 1.0f : damageFraction);
    message.damage         = static_cast<unsigned char>(clamped * 255.0f);
    message.chuteNetworkId = chuteNetworkId;
    PostRemoteEvent* const event = new PostRemoteEvent(kCategory, MSG_PARACHUTE_CANOPY, false, &message,
                                                       sizeof(message), 0.0f);
    game->sendGameEventIfConnected(static_cast<unsigned int>(connectionId), event);
}

void serverParachuteSettingsChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendParachuteSettings(it->first);
}

void serverRagdollSettingsChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendRagdollSettings(it->first);
}

void serverRecoilSettingsChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendRecoilSettings(it->first);
}

void serverDeviationSettingsChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendDeviationSettings(it->first);
}

void serverCovertReloadSettingsChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendCovertReloadSettings(it->first);
}

// ---- Client ----

void clientHandleRagdollSettings(const void* payload)
{
    RagdollSettingsMessage message;
    if (!payload)
        return;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kRagdollSettingsVersion)
        return;
    anim::ragdoll_settings::setServerMask(message.switches);
    tempragdoll::line("server switches=%05x", static_cast<unsigned int>(message.switches));   // [TEMP]
}

void clientHandleRecoilSettings(const void* payload)
{
    RecoilSettingsMessage message;
    if (!payload)
        return;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kRecoilSettingsVersion)
        return;
    recoil_settings::receiveServerValue(message.firstFrameKickRestored != 0);
}

void clientHandleDeviationSettings(const void* payload)
{
    DeviationVisibleSettingsMessage message;
    if (!payload)
        return;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kDeviationVisibleSettingsVersion)
        return;
    deviation_visible::Values values;
    values.visible        = message.visible != 0;
    values.holdRemovesAll = message.holdRemovesAll != 0;
    values.maxSway        = message.maxSway;
    values.swayScale      = message.swayScale;
    values.kickScale      = message.kickScale;
    values.kickSmooth     = message.kickSmooth;
    values.ratio          = static_cast<float>(message.ratioPercent) * 0.01f;
    deviation_visible::receiveServerValue(values);
    tempdeviation::line("server visible=%d maxSway=%.2f swayScale=%.2f kickScale=%.2f holdRemovesAll=%d", // [TEMP]
                        values.visible ? 1 : 0, values.maxSway, values.swayScale, values.kickScale,
                        values.holdRemovesAll ? 1 : 0);
}

void clientHandleCovertReloadSettings(const void* payload)
{
    CovertReloadSettingsMessage message;
    if (!payload)
        return;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kCovertReloadSettingsVersion)
        return;
    covert_reload::receiveServerPolicy(message.enabled != 0, message.friendlyRadius, message.minFriendlies);
    covert_reload::tempLog("[covert-reload-client] settings received enabled=%d radius=%d need=%d",
                           static_cast<int>(message.enabled), static_cast<int>(message.friendlyRadius),
                           static_cast<int>(message.minFriendlies));                 // [TEMP]
}

// The values are written directly, not through the setters: those are the server's console side.
void clientHandleParachuteSettings(const void* payload)
{
    ParachuteSettingsMessage message;
    if (!payload)
        return;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kParachuteSettingsVersion)
        return;
    parachute_settings::deathAnimation() = message.deathAnimation != 0 ? 1 : 0;
    parachute_settings::stiffness() = message.stiffness > 200 ? 200 : message.stiffness;
    parachute_settings::joint() = message.joint != 0 ? 1 : 0;
    parachute_settings::headHang() = message.headHang > 90 ? 90 : message.headHang;
    parachute_settings::armStiffness() = message.armStiffness > 200 ? 200 : message.armStiffness;
    parachute_settings::legStiffness() = message.legStiffness > 200 ? 200 : message.legStiffness;
    parachute_settings::reach() = message.reach != 0 ? 1 : 0;
}

void clientHandleParachuteCanopy(const void* payload)
{
    ParachuteCanopy message;
    if (!payload)
        return;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kParachuteCanopyVersion)
        return;
    world::clientSetParachuteCanopy(message.chuteNetworkId, static_cast<float>(message.damage) / 255.0f);
}

void clientRegisterListener()
{
    if (eventManager)
        eventManager->registerEventHandler(kCategory, &clientListener(), 0);
}

void clientUnregisterListener()
{
    if (eventManager)
        eventManager->unregisterEventHandler(kCategory, &clientListener());
    clientReset();
}

void clientSendHello()
{
    ClientState& c = client();
    c.state          = CLIENT_WAITING;
    c.helloTime      = clientNow();
    c.serverProtocol = 0;
    c.serverCaps     = 0;
    c.fineRule       = kRetailRule;
    // The client can use every message this build knows.
    sendHandshake(0xFFFFFFFFu, MSG_HELLO,
                  CAP_HIT_DETAILS | CAP_TEAM_HIT_DETAILS | CAP_OTHERS_HIT_DETAILS | CAP_REAL_SHOTS
                      | CAP_FINE_AXIS
                      | CAP_KILL_DISTANCE | CAP_KILL_VEHICLE | CAP_KILLFEED_POLICY
                      | CAP_VEHICLE_DESTROYED | CAP_SUPPRESSION | CAP_PARACHUTE_CANOPY
                      | CAP_PARACHUTE_SETTINGS | CAP_RICOCHET_SETTINGS
                      | CAP_FLYBY_SETTINGS | CAP_RICOCHET_SURFACES | CAP_RAGDOLL_SETTINGS
                      | CAP_FIRERATE_SET | CAP_FIRERATE_MODE | CAP_KILL_EXPLOSION
                      | CAP_COVERT_RELOAD_SETTINGS | CAP_RECOIL_SETTINGS
                      | CAP_DEVIATION_VISIBLE, true);
}

void clientHandleWelcome(const void* payload)
{
    Handshake welcome;
    if (!readHandshake(payload, welcome))
        return;
    ClientState& c = client();
    c.state          = CLIENT_OPENBF2;
    c.serverProtocol = welcome.protocolVersion;
    c.serverCaps     = welcome.capabilities;
}

namespace {
// Kill distances waiting for their KilledByEvent, by victim player id. The server sends each one right
// before the kill event in the same queue, so an entry normally lives for one event dispatch.
struct StoredKillDistance
{
    unsigned int  killerPlayerId;
    float         metres;
    double        time;
    unsigned char flags;            // [CHOSEN, not recovered] KillDistance::flags
};

std::map<unsigned int, StoredKillDistance>& storedKillDistances()
{
    static std::map<unsigned int, StoredKillDistance> value;
    return value;
}
} // namespace

void clientHandleKillDistance(const void* payload)
{
    if (!payload)
        return;
    KillDistance message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kKillDistanceVersion || !(message.metres >= 0.0f))
        return;                                       // unknown layout or a NaN: ignored
    const double now = clientNow();
    std::map<unsigned int, StoredKillDistance>& store = storedKillDistances();
    for (std::map<unsigned int, StoredKillDistance>::iterator it = store.begin(); it != store.end();)
    {
        if (now - it->second.time > kKillDistanceMaxAgeSeconds)
            store.erase(it++);
        else
            ++it;
    }
    StoredKillDistance entry;
    entry.killerPlayerId = message.killerPlayerId;
    entry.metres         = message.metres;
    entry.time           = now;
    entry.flags          = message.flags;
    store[message.victimPlayerId] = entry;
}

bool clientTakeKillDistance(unsigned int victimPlayerId, unsigned int killerPlayerId, float& metres)
{
    unsigned char flags = 0;
    return clientTakeKillDistance(victimPlayerId, killerPlayerId, metres, flags);
}

bool clientTakeKillDistance(unsigned int victimPlayerId, unsigned int killerPlayerId, float& metres,
                            unsigned char& flags)
{
    flags = 0;
    std::map<unsigned int, StoredKillDistance>& store = storedKillDistances();
    std::map<unsigned int, StoredKillDistance>::iterator it = store.find(victimPlayerId);
    if (it == store.end())
        return false;
    const StoredKillDistance entry = it->second;
    store.erase(it);
    if (entry.killerPlayerId != killerPlayerId || clientNow() - entry.time > kKillDistanceMaxAgeSeconds)
        return false;
    metres = entry.metres;
    flags = entry.flags;
    return true;
}

namespace {
// Destroyed-vehicle kills waiting for their KilledByEvent, by victim player id (as for the distances).
struct StoredKillVehicle
{
    unsigned int killerPlayerId;
    unsigned int templateId;
    double       time;
};

std::map<unsigned int, StoredKillVehicle>& storedKillVehicles()
{
    static std::map<unsigned int, StoredKillVehicle> value;
    return value;
}
} // namespace

void clientHandleKillVehicle(const void* payload)
{
    if (!payload)
        return;
    KillVehicle message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kKillVehicleVersion || !(message.flags & kKillVehicleDestroyed))
        return;                                       // unknown layout or nothing destroyed: ignored
    const double now = clientNow();
    std::map<unsigned int, StoredKillVehicle>& store = storedKillVehicles();
    for (std::map<unsigned int, StoredKillVehicle>::iterator it = store.begin(); it != store.end();)
    {
        if (now - it->second.time > kKillDistanceMaxAgeSeconds)
            store.erase(it++);
        else
            ++it;
    }
    StoredKillVehicle entry;
    entry.killerPlayerId = message.killerPlayerId;
    entry.templateId     = message.templateId;
    entry.time           = now;
    store[message.victimPlayerId] = entry;
}

bool clientTakeKillVehicle(unsigned int victimPlayerId, unsigned int killerPlayerId, unsigned int& templateId)
{
    std::map<unsigned int, StoredKillVehicle>& store = storedKillVehicles();
    std::map<unsigned int, StoredKillVehicle>::iterator it = store.find(victimPlayerId);
    if (it == store.end())
        return false;
    const StoredKillVehicle entry = it->second;
    store.erase(it);
    if (entry.killerPlayerId != killerPlayerId || clientNow() - entry.time > kKillDistanceMaxAgeSeconds)
        return false;
    templateId = entry.templateId;
    return true;
}

namespace {
// [CHOSEN, not recovered] Vehicle explosion kills waiting for their KilledByEvent, by victim player id.
struct StoredKillExplosion
{
    unsigned int killerPlayerId;
    unsigned int templateId;
    double       time;
};

std::map<unsigned int, StoredKillExplosion>& storedKillExplosions()
{
    static std::map<unsigned int, StoredKillExplosion> value;
    return value;
}
} // namespace

void clientHandleKillExplosion(const void* payload)
{
    if (!payload)
        return;
    KillExplosion message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kKillExplosionVersion)
        return;                                       // unknown layout: ignored
    const double now = clientNow();
    std::map<unsigned int, StoredKillExplosion>& store = storedKillExplosions();
    for (std::map<unsigned int, StoredKillExplosion>::iterator it = store.begin(); it != store.end();)
    {
        if (now - it->second.time > kKillDistanceMaxAgeSeconds)
            store.erase(it++);
        else
            ++it;
    }
    StoredKillExplosion entry;
    entry.killerPlayerId = message.killerPlayerId;
    entry.templateId     = message.templateId;
    entry.time           = now;
    store[message.victimPlayerId] = entry;
}

bool clientTakeKillExplosion(unsigned int victimPlayerId, unsigned int killerPlayerId, unsigned int& templateId)
{
    std::map<unsigned int, StoredKillExplosion>& store = storedKillExplosions();
    std::map<unsigned int, StoredKillExplosion>::iterator it = store.find(victimPlayerId);
    if (it == store.end())
        return false;
    const StoredKillExplosion entry = it->second;
    store.erase(it);
    if (entry.killerPlayerId != killerPlayerId || clientNow() - entry.time > kKillDistanceMaxAgeSeconds)
        return false;
    templateId = entry.templateId;
    return true;
}

namespace {
// Destroyed vehicles waiting for the HUD's next update, oldest first.
struct StoredVehicleDestroyed
{
    VehicleDestroyed message;
    double           time;
};

std::deque<StoredVehicleDestroyed>& storedVehicleDestroyed()
{
    static std::deque<StoredVehicleDestroyed> value;
    return value;
}
} // namespace

void clientHandleVehicleDestroyed(const void* payload)
{
    if (!payload)
        return;
    StoredVehicleDestroyed entry;
    std::memcpy(&entry.message, payload, sizeof(entry.message));
    if (entry.message.version != kVehicleDestroyedVersion || !(entry.message.metres >= 0.0f))
        return;                                       // unknown layout or a NaN: ignored
    entry.time = clientNow();
    storedVehicleDestroyed().push_back(entry);
}

bool clientTakeVehicleDestroyed(VehicleDestroyed& out)
{
    std::deque<StoredVehicleDestroyed>& store = storedVehicleDestroyed();
    while (!store.empty())
    {
        const StoredVehicleDestroyed entry = store.front();
        store.pop_front();
        if (clientNow() - entry.time > kVehicleDestroyedMaxAgeSeconds)
            continue;
        out = entry.message;
        return true;
    }
    return false;
}

namespace {
// The kill feed policy the server sent (MSG_KILLFEED_POLICY); none from a vanilla server.
struct StoredKillfeedPolicy
{
    bool                  present;
    KillfeedPolicyMessage message;
};

StoredKillfeedPolicy& storedKillfeedPolicy()
{
    static StoredKillfeedPolicy value = {false, KillfeedPolicyMessage()};
    return value;
}
} // namespace

void clientHandleKillfeedPolicy(const void* payload)
{
    if (!payload)
        return;
    KillfeedPolicyMessage message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kKillfeedPolicyVersion)
        return;                                       // unknown layout: ignored
    StoredKillfeedPolicy& stored = storedKillfeedPolicy();
    stored.present = true;
    stored.message = message;
}

bool clientKillfeedPolicy(KillfeedPolicyMessage& out)
{
    const StoredKillfeedPolicy& stored = storedKillfeedPolicy();
    if (!stored.present)
        return false;
    out = stored.message;
    return true;
}

namespace {
// The latest suppression meter not yet taken; only the newest one matters.
struct StoredSuppression
{
    bool               fresh;
    SuppressionMessage message;
};

StoredSuppression& storedSuppression()
{
    static StoredSuppression value = {false, SuppressionMessage()};
    return value;
}
} // namespace

void clientHandleSuppression(const void* payload)
{
    if (!payload)
        return;
    SuppressionMessage message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kSuppressionVersion || !(message.level >= 0.0f) || !(message.size >= 1.0f)
        || !(message.lockSeconds >= 0.0f) || !(message.reductionPerSecond >= 0.0f))
        return;                                       // unknown layout or a NaN: ignored
    storedSuppression().fresh   = true;
    storedSuppression().message = message;
}

bool clientTakeSuppression(SuppressionMessage& out)
{
    StoredSuppression& stored = storedSuppression();
    if (!stored.fresh)
        return false;
    stored.fresh = false;
    out = stored.message;
    return true;
}

void clientHandleRicochetSettings(const void* payload)
{
    if (!payload)
        return;
    RicochetSettingsMessage message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kRicochetSettingsVersion)
        return;                                       // unknown layout: ignored
    ricochet_settings::receiveServerRule(message.baseSpeedLoss,                 // clamped there
                                         message.speedLossPerDegree * 0.01f, message.extraDrag);
}

void clientHandleFlyBySettings(const void* payload)
{
    if (!payload)
        return;
    FlyBySettingsMessage message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kFlyBySettingsVersion)
        return;                                       // unknown layout: ignored
    flyby::receiveServerRadius(message.radius);       // clamped there
}

void clientHandleRicochetSurfaces(const void* payload)
{
    if (!payload)
        return;
    RicochetSurfacesMessage message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != kRicochetSurfacesVersion || message.count > kRicochetSurfacesPerMessage)
        return;                                       // unknown layout: ignored
    ricochet_settings::SurfaceTable& table = ricochet_settings::clientSurfaces();
    if (message.flags & kRicochetSurfacesClear)
        table.clear();
    for (int i = 0; i < kRicochetProjectileCount; ++i)
        table.angleScale[i] = ricochet_settings::clampAngleScale(message.angleScale[i]);
    for (int i = 0; i < message.count; ++i)
    {
        const RicochetSurfaceEntry& entry = message.entries[i];
        table.rules[entry.material] = ricochet_settings::surfaceRule(entry.maxChance, entry.criticalTenths,
                                                                     entry.widthTenths);   // clamped there
    }
}

void clientReset()
{
    ClientState& c = client();
    c.state          = CLIENT_NOT_CONNECTED;
    c.helloTime      = 0.0;
    c.serverProtocol = 0;
    c.serverCaps     = 0;
    c.fineRule       = kRetailRule;
    storedKillDistances().clear();
    storedKillVehicles().clear();
    storedKillExplosions().clear();
    storedVehicleDestroyed().clear();
    storedKillfeedPolicy().present = false;
    storedSuppression().fresh = false;
    ricochet_settings::forgetServerRule();
    anim::ragdoll_settings::forgetServerMask();
    covert_reload::forgetServerPolicy();
    recoil_settings::forgetServerValue();
    deviation_visible::forgetServerValue();
    flyby::forgetServerRadius();
    firerateoverrides::clientReset();
}

ClientHandshakeState clientState()
{
    ClientState& c = client();
    if (c.state == CLIENT_WAITING && clientNow() - c.helloTime > kWelcomeTimeoutSeconds)
    {
        c.state = CLIENT_VANILLA;
    }
    return c.state;
}

unsigned int clientServerProtocolVersion()
{
    return clientState() == CLIENT_OPENBF2 ? client().serverProtocol : 0u;
}

unsigned int clientServerCapabilities()
{
    return clientState() == CLIENT_OPENBF2 ? client().serverCaps : 0u;
}

bool clientReceivesRealShots(const world::IPlayer* shooter)
{
    if (!gameLogic || gameLogic->isServer())
        return false;
    if (shooter && !shooter->getIsRemote())
        return false;
    return (clientServerCapabilities() & CAP_REAL_SHOTS) != 0;
}

bool clientFineAxis(int inputIndex)
{
    ClientState& c = client();
    const bool wanted = g_fineAxisClient && (clientServerCapabilities() & CAP_FINE_AXIS) != 0;
    // One change at a time: the previous one must have taken effect.
    if (game && wanted != c.fineRule.fine && inputIndex >= c.fineRule.firstIndex)
    {
        c.fineRule.fine       = wanted;
        c.fineRule.firstIndex = inputIndex + fineAxisLeadIndices();
        FineAxisFrom message = { kFineAxisVersion, static_cast<unsigned char>(wanted ? 1 : 0),
                                 { 0, 0 }, c.fineRule.firstIndex };
        game->sendGameEvent(0xFFFFFFFFu,
                            new PostRemoteEvent(kCategory, MSG_FINE_AXIS_FROM, false, &message,
                                                sizeof(message), 0.0f));
        std::fprintf(stderr, "[openbf2] %s axis steps from input %d\n", wanted ? "fine" : "retail",
                     message.firstIndex);
    }
    return ruleFine(c.fineRule, inputIndex);
}

} // namespace openbf2_channel

namespace {
const char* const kOpenBf2ChannelConsoleTag = "openbf2.channel";
} // namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN(fineMouse, bool, true, openbf2_channel::clientFineAxisEnabled(),
                        openbf2_channel::setClientFineAxisEnabled, kOpenBf2ChannelConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.fineMouse", bool, true, openbf2_channel::serverFineAxisEnabled(),
                              openbf2_channel::setServerFineAxisEnabled, kOpenBf2ChannelConsoleTag)

std::list<ConsoleObject*>& openBf2ChannelConsoleObjects()
{
    return consoleBindingList(kOpenBf2ChannelConsoleTag);
}

} // namespace hfe
} // namespace dice
