// [CHOSEN, not recovered] The OpenBF2 extension channel (handshake, hit details, real shots and finer axis steps). See
// OpenBF2Channel.h.

#include "OpenBF2Channel.h"

#include "GameEvent.h"
#include "../IGame.h"
#include "../GameServer/NetTuning.h"                   // openbf2.sv.hitConfirmDetails -> CAP_HIT_DETAILS
#include "../Main/PendingHitEffects.h"                 // the client's use of MSG_HIT_DETAILS
#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/EventManager.h"
#include "../../Core/SimulationTickRate.h"             // the lead of the finer axis steps
#include "../../Core/System.h"                         // the welcome timeout clock
#include "../Objects/IPlayer.h"                        // sendRealShot: the viewer's position
#include "../IGameLogic.h"                             // clientReceivesRealShots: pure client only
#include "../Objects/IObject.h"
#include "../../Scene/Object/PlayerManager.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace openbf2_channel {

// The payloads must fit PostRemoteEvent's 52-byte buffer; the layouts are the wire format.
static_assert(sizeof(Handshake) == 12, "Handshake is a 12-byte wire payload");
static_assert(sizeof(HitDetails) == 0x34, "HitDetails is the 52-byte PostRemoteEvent payload");
static_assert(sizeof(RealShot) == 32, "RealShot is a 32-byte wire payload");
static_assert(sizeof(FineAxisFrom) == 8, "FineAxisFrom is an 8-byte wire payload");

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

// The client's category 7 listener: the welcome. Unknown message types (and the server-bound hello)
// are ignored.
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
    if (eventManager)
        eventManager->registerEventHandler(kCategory, &serverListener(), 0);
}

void serverUnregisterListener()
{
    if (eventManager)
        eventManager->unregisterEventHandler(kCategory, &serverListener());
    peers().clear();
}

void serverForgetConnection(int connectionId)
{
    peers().erase(connectionId);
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
    if (g_fineAxisServer)
        caps |= CAP_FINE_AXIS;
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

// ---- Client ----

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
    sendHandshake(0xFFFFFFFFu, MSG_HELLO, CAP_HIT_DETAILS | CAP_TEAM_HIT_DETAILS | CAP_OTHERS_HIT_DETAILS
                                          | CAP_REAL_SHOTS | CAP_FINE_AXIS, true);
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

void clientReset()
{
    ClientState& c = client();
    c.state          = CLIENT_NOT_CONNECTED;
    c.helloTime      = 0.0;
    c.serverProtocol = 0;
    c.serverCaps     = 0;
    c.fineRule       = kRetailRule;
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
