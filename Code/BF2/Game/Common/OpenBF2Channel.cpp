// [CHOSEN, not recovered] The OpenBF2 extension channel (handshake and ricochet messages). See
// OpenBF2Channel.h.

#include "OpenBF2Channel.h"

#include "GameEvent.h"
#include "../IGame.h"
#include "../Objects/Projectiles/RicochetSettings.h"   // [CHOSEN, not recovered] openbf2.sv.ricochet.*
#include "../../Core/EventManager.h"
#include "../../Core/System.h"                         // the welcome timeout clock

#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace openbf2_channel {

// The payloads must fit PostRemoteEvent's 52-byte buffer; the layouts are the wire format.
static_assert(sizeof(Handshake) == 12, "Handshake is a 12-byte wire payload");
static_assert(sizeof(RicochetSettingsMessage) == 8, "RicochetSettingsMessage is an 8-byte wire payload");
static_assert(sizeof(RicochetSurfacesMessage) == 52, "RicochetSurfacesMessage is a 52-byte wire payload");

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

void sendRicochetSettings(int connectionId);
void sendRicochetSurfaces(int connectionId);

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
    sendRicochetSettings(connectionId);   // [CHOSEN, not recovered] right after the welcome
    sendRicochetSurfaces(connectionId);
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

// The client's category 7 listener: the welcome and the ricochet messages. Unknown message types (and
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
        else if (id == MSG_RICOCHET_SETTINGS)
            clientHandleRicochetSettings(userData);
        else if (id == MSG_RICOCHET_SURFACES)
            clientHandleRicochetSurfaces(userData);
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
    return CAP_RICOCHET_SETTINGS | CAP_RICOCHET_SURFACES;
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

void serverRicochetSettingsChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendRicochetSettings(it->first);
}

void serverRicochetSurfacesChanged()
{
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendRicochetSurfaces(it->first);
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
    sendHandshake(0xFFFFFFFFu, MSG_HELLO, CAP_RICOCHET_SETTINGS | CAP_RICOCHET_SURFACES, true);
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
    ricochet_settings::forgetServerRule();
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
