// [CHOSEN, not recovered] The OpenBF2 extension channel (handshake, suppression and fire-rate messages).
// See OpenBF2Channel.h.

#include "OpenBF2Channel.h"

#include "GameEvent.h"
#include "../IGame.h"
#include "../Objects/Weapons/FireComponents/FireRateOverrides.h"   // [CHOSEN, not recovered] openbf2.sv.fireRate
#include "../../Core/EventManager.h"
#include "../../Core/System.h"                         // the welcome timeout clock

#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace openbf2_channel {

// The payloads must fit PostRemoteEvent's 52-byte buffer; the layouts are the wire format.
static_assert(sizeof(Handshake) == 12, "Handshake is a 12-byte wire payload");
static_assert(sizeof(FireRateSetMessage) == 52, "FireRateSetMessage is a 52-byte wire payload");
static_assert(sizeof(FireRateModeMessage) == 8, "FireRateModeMessage is an 8-byte wire payload");
static_assert(sizeof(SuppressionMessage) == 20, "SuppressionMessage is a 20-byte wire payload");

namespace {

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
    peers()[connectionId] = peer;
    sendHandshake(static_cast<unsigned int>(connectionId), MSG_WELCOME, peer.announcedCapabilities, false);
    firerateoverrides::serverSendAll(connectionId);   // [CHOSEN, not recovered] right after the welcome
}

// The server's category 7 listener. Only MSG_HELLO is meant for it; everything else is ignored.
class ServerListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode* node, void* userData)
    {
        if (category != kCategory || id != MSG_HELLO || !node)
            return;
        // PostRemoteEvent::executeServer posts a RemoteEvent carrying the sender's connection id.
        serverHandleHello(static_cast<RemoteEvent*>(node)->m_connectionId, userData);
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
};

ClientState& client()
{
    static ClientState value = { CLIENT_NOT_CONNECTED, 0.0, 0, 0 };
    return value;
}

double clientNow()
{
    return g_system ? g_system->getWallClockTime() : 0.0;
}

// The client's category 7 listener: the welcome and the fire-rate messages. Unknown message types (and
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
        else if (id == MSG_SUPPRESSION)
            clientHandleSuppression(userData);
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

} // namespace

// ---- Server ----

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
    unsigned int caps = CAP_FIRERATE_SET | CAP_FIRERATE_MODE;
    caps |= CAP_SUPPRESSION;
    return caps;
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
    // The client can use every message this build knows.
    sendHandshake(0xFFFFFFFFu, MSG_HELLO, CAP_SUPPRESSION | CAP_FIRERATE_SET | CAP_FIRERATE_MODE, true);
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

void clientReset()
{
    ClientState& c = client();
    c.state          = CLIENT_NOT_CONNECTED;
    c.helloTime      = 0.0;
    c.serverProtocol = 0;
    c.serverCaps     = 0;
    firerateoverrides::clientReset();
    storedSuppression().fresh = false;
}

ClientHandshakeState clientState()
{
    ClientState& c = client();
    if (c.state == CLIENT_WAITING && clientNow() - c.helloTime > kWelcomeTimeoutSeconds)
        c.state = CLIENT_VANILLA;
    return c.state;
}

unsigned int clientServerProtocolVersion()
{
    return client().state == CLIENT_OPENBF2 ? client().serverProtocol : 0u;
}

unsigned int clientServerCapabilities()
{
    return client().state == CLIENT_OPENBF2 ? client().serverCaps : 0u;
}

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice
