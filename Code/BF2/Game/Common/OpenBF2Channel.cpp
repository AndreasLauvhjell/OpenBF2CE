// [CHOSEN, not recovered] The OpenBF2 extension channel. See OpenBF2Channel.h.

#include "OpenBF2Channel.h"

#include "GameEvent.h"
#include "../IGame.h"
#include "../../Core/ConsoleObjectMacro.h"
#include "../../Core/EventManager.h"

#include <climits>
#include <cstdio>
#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace openbf2_channel {

static_assert(sizeof(Handshake) == 12, "Handshake is a 12-byte wire payload");
static_assert(sizeof(FineAxisFrom) == 8, "FineAxisFrom is an 8-byte wire payload");

namespace {

bool g_fineAxisEnabled = true;           // on when both ends agree; 0 forces retail steps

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
    unsigned int capabilities;           // what the client announced
    FineRule     fineRule;
};

std::map<int, Peer>& peers()
{
    static std::map<int, Peer> value;
    return value;
}

unsigned int serverCapabilities()
{
    return g_fineAxisEnabled ? static_cast<unsigned int>(CAP_FINE_AXIS) : 0u;
}

void serverHandleHello(int connectionId, const void* payload)
{
    Handshake hello;
    if (connectionId < 0 || !readHandshake(payload, hello))
        return;                                       // malformed or foreign: ignored
    const Peer peer = { hello.capabilities, kRetailRule };
    peers()[connectionId] = peer;
    sendHandshake(static_cast<unsigned int>(connectionId), MSG_WELCOME, serverCapabilities(), false);
    std::fprintf(stderr, "[openbf2.sv] connection %d: OpenBF2 client, caps 0x%x\n", connectionId,
                 hello.capabilities);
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
    unsigned int serverCaps;             // 0 until a welcome arrives
    FineRule     fineRule;
};

ClientState& client()
{
    static ClientState value = { 0, kRetailRule };
    return value;
}

void clientReset()
{
    client().serverCaps = 0;
    client().fineRule   = kRetailRule;
}

class ClientListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode*, void* userData)
    {
        Handshake welcome;
        if (category != kCategory || id != MSG_WELCOME || !readHandshake(userData, welcome))
            return;
        client().serverCaps = welcome.capabilities;
        std::fprintf(stderr, "[openbf2] server handshake: OpenBF2, caps 0x%x\n", welcome.capabilities);
    }
};

ClientListener& clientListener()
{
    static ClientListener value;
    return value;
}

} // namespace

bool fineAxisEnabled()
{
    return g_fineAxisEnabled;
}

void setFineAxisEnabled(bool enabled)
{
    if (g_fineAxisEnabled == enabled)
        return;
    g_fineAxisEnabled = enabled;
    // Tell connected clients what the server accepts now.
    for (std::map<int, Peer>::const_iterator it = peers().begin(); it != peers().end(); ++it)
        sendHandshake(static_cast<unsigned int>(it->first), MSG_WELCOME, serverCapabilities(), false);
}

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

bool serverFineAxis(int connectionId, int inputIndex)
{
    std::map<int, Peer>::const_iterator it = peers().find(connectionId);
    return it != peers().end() && ruleFine(it->second.fineRule, inputIndex);
}

// ---- Client ----

void clientRegisterListener()
{
    clientReset();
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
    clientReset();
    sendHandshake(0xFFFFFFFFu, MSG_HELLO, CAP_FINE_AXIS, true);
}

bool clientFineAxis(int inputIndex)
{
    ClientState& c = client();
    const bool wanted = g_fineAxisEnabled && (c.serverCaps & CAP_FINE_AXIS) != 0;
    // One change at a time: the previous one must have taken effect.
    if (game && wanted != c.fineRule.fine && inputIndex >= c.fineRule.firstIndex)
    {
        c.fineRule.fine       = wanted;
        c.fineRule.firstIndex = inputIndex + kFineAxisLeadIndices;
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

struct FineMouseSetting
{
    void set(bool enabled) { openbf2_channel::setFineAxisEnabled(enabled); }
    bool get() const { return openbf2_channel::fineAxisEnabled(); }
};

FineMouseSetting g_fineMouseSetting;
} // namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY(fineMouse, bool, &g_fineMouseSetting, set, get, kOpenBf2ChannelConsoleTag)

std::list<ConsoleObject*>& openBf2ChannelConsoleObjects()
{
    return consoleBindingList(kOpenBf2ChannelConsoleTag);
}

} // namespace hfe
} // namespace dice
