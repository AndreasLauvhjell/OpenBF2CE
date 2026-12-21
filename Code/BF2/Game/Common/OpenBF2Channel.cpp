// [CHOSEN, not recovered] The OpenBF2 extension channel (handshake and parachute messages). See
// OpenBF2Channel.h.

#include "OpenBF2Channel.h"

#include "GameEvent.h"
#include "../IGame.h"
#include "../GameServer/ParachuteSettings.h"           // [CHOSEN, not recovered] openbf2.sv.parachute.*
#include "../Objects/Game/Parachute.h"                 // clientSetParachuteCanopy
#include "../../Core/EventManager.h"

#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace openbf2_channel {

// The payloads must fit PostRemoteEvent's 52-byte buffer; the layouts are the wire format.
static_assert(sizeof(Handshake) == 12, "Handshake is a 12-byte wire payload");
static_assert(sizeof(ParachuteCanopy) == 4, "ParachuteCanopy is a 4-byte wire payload");
static_assert(sizeof(ParachuteSettingsMessage) == 8, "ParachuteSettingsMessage is an 8-byte wire payload");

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
};

std::map<int, Peer>& peers()
{
    static std::map<int, Peer> value;
    return value;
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

void serverHandleHello(int connectionId, const void* payload)
{
    Handshake hello;
    if (connectionId < 0 || !readHandshake(payload, hello))
        return;                                       // malformed or foreign: ignored
    Peer peer;
    peer.protocolVersion = hello.protocolVersion;
    peer.capabilities    = hello.capabilities;
    peers()[connectionId] = peer;
    sendHandshake(static_cast<unsigned int>(connectionId), MSG_WELCOME, serverCapabilities(), false);
    sendParachuteSettings(connectionId);              // right after the welcome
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

bool& clientWelcomed()
{
    static bool value = false;
    return value;
}

// The client's category 7 listener: the welcome and the parachute messages. Unknown message types
// (and the server-bound hello) are ignored.
class ClientListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode*, void* userData)
    {
        if (category != kCategory || !userData)
            return;
        if (id == MSG_WELCOME)
            clientHandleWelcome(userData);
        else if (id == MSG_PARACHUTE_CANOPY)
            clientHandleParachuteCanopy(userData);
        else if (id == MSG_PARACHUTE_SETTINGS)
            clientHandleParachuteSettings(userData);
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
    return CAP_PARACHUTE_CANOPY | CAP_PARACHUTE_SETTINGS;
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

// ---- Client ----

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
    clientWelcomed() = false;
    // The client can use every message this build knows.
    sendHandshake(0xFFFFFFFFu, MSG_HELLO, CAP_PARACHUTE_CANOPY | CAP_PARACHUTE_SETTINGS, true);
}

void clientHandleWelcome(const void* payload)
{
    Handshake welcome;
    if (!readHandshake(payload, welcome))
        return;
    clientWelcomed() = true;
}

void clientReset()
{
    clientWelcomed() = false;
}

bool clientServerIsOpenBf2()
{
    return clientWelcomed();
}

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice
