// [CHOSEN, not recovered] The OpenBF2 extension channel: messages between OpenBF2 clients and OpenBF2
// servers that a vanilla peer drops unread. No retail image has it.
//
// This tree carries only the handshake and the fly-by settings message. Message ids 1-10, 12-14 and
// capability bits 0-10, 12-14 are reserved for other OpenBF2 features, so the wire format stays
// compatible with builds that add more messages.
//
// Carrier: a PostRemoteEvent in event category 7, in both directions. No retail 1.50 image (BF2.exe,
// bf2_w32ded.exe, the Linux bf2) registers a category 7 handler, and EventManager::postEvent releases
// an event whose category has no handler without dispatching it, so a vanilla client and a vanilla
// server both drop these messages silently. The event id is the message type; the payload (at most
// PostRemoteEvent's 0x34 bytes) starts with a version byte. Unknown types and unknown versions are
// ignored, never misread. Messages are event-driven only, never per tick.
//
// Handshake: after joining, an OpenBF2 client sends MSG_HELLO (magic, protocol version, its
// capability bits). An OpenBF2 server records the capabilities per connection and answers with
// MSG_WELCOME (its version and capabilities). The server sends an extension message only to a
// connection that announced the matching capability; the client uses a server feature only when the
// welcome announced it. A vanilla server never answers: after kWelcomeTimeoutSeconds the client
// treats the server as vanilla.
#ifndef GAME_COMMON_OPENBF2CHANNEL_H
#define GAME_COMMON_OPENBF2CHANNEL_H

#include "../IEventListener.h"

namespace dice {
namespace hfe {
namespace openbf2_channel {

// The event category the channel uses (unused by retail, inside EventManager's handler array).
const EventCategory kCategory = static_cast<EventCategory>(7);

// Message types (the PostRemoteEvent event id).
enum MessageType
{
    MSG_HELLO         = 0,   // client -> server, once after joining: Handshake
    MSG_WELCOME       = 3,   // server -> client, the answer to MSG_HELLO: Handshake
    MSG_FLYBY_SETTINGS = 11  // server -> CAP_FLYBY_SETTINGS client: FlyBySettingsMessage, after the welcome
};

// Capability bits, announced in MSG_HELLO (what the client can use) and MSG_WELCOME (what the server
// sends now).
enum Capability
{
    CAP_FLYBY_SETTINGS = 1u << 11  // MSG_FLYBY_SETTINGS
};

// "OBF2" read as a little-endian 32-bit value.
const unsigned int  kMagic = 0x3246424Fu;
// The channel protocol version both sides announce.
const unsigned char kProtocolVersion = 1;
const unsigned char kHandshakeVersion = 1;
// A client that got no welcome this long after its hello treats the server as vanilla.
const double kWelcomeTimeoutSeconds = 5.0;

// MSG_HELLO and MSG_WELCOME payload, 12 bytes.
struct Handshake
{
    unsigned char  version;           // kHandshakeVersion
    unsigned char  protocolVersion;   // the sender's kProtocolVersion
    unsigned short reserved;          // 0
    unsigned int   magic;             // kMagic
    unsigned int   capabilities;      // Capability bits
};

// MSG_FLYBY_SETTINGS layout version.
const unsigned char kFlyBySettingsVersion = 1;

// MSG_FLYBY_SETTINGS payload, 4 bytes: the server's openbf2.sv.flyBy.radius, which the client uses for
// the fly-by sphere of its own soldier (Physics/FlyBySettings.h).
struct FlyBySettingsMessage
{
    unsigned char  version;         // kFlyBySettingsVersion
    unsigned char  radius;          // metres, 0 = no fly-by sound
    unsigned short reserved;        // 0
};

// ---- Server ----

// Sends one extension message to connectionId if it announced capability, or with connectionId -1 to
// every handshaked connection that announced it except skipConnectionId.
void serverSendExtension(int connectionId, unsigned int capability, MessageType type, const void* payload,
                         unsigned int size, int skipConnectionId = -1);

// Registers / unregisters the server's category 7 listener (GameServer constructor / shutdown).
void serverRegisterListener();
void serverUnregisterListener();

// Forgets a closed connection's handshake (GameServer::closeClientConnection).
void serverForgetConnection(int connectionId);

// The capabilities the client on this connection announced; 0 for a vanilla client, a bot or an
// unknown connection. On the server the connection id is the player id.
unsigned int serverClientCapabilities(int connectionId);

// The capabilities the server announces now.
unsigned int serverCapabilities();

// Re-sends the fly-by radius (flyby::serverRadius) to every CAP_FLYBY_SETTINGS connection. Called by
// the openbf2.sv.flyBy.radius setter; a new connection gets it right after its welcome.
void serverFlyBySettingsChanged();

// ---- Client ----

enum ClientHandshakeState
{
    CLIENT_NOT_CONNECTED = 0,   // no hello sent on this connection yet
    CLIENT_WAITING       = 1,   // hello sent, no welcome yet
    CLIENT_OPENBF2       = 2,   // welcome received
    CLIENT_VANILLA       = 3    // no welcome within kWelcomeTimeoutSeconds
};

// Registers / unregisters the client's category 7 listener (GameClient constructor / shutdown). The
// listener dispatches the welcome and the fly-by settings.
void clientRegisterListener();
void clientUnregisterListener();

// Sends the hello to the server (GameClient, after it told the server it is ready).
void clientSendHello();

// A welcome arrived. payload is the 52-byte event buffer.
void clientHandleWelcome(const void* payload);

// The server's fly-by radius arrived. payload is the 52-byte event buffer.
void clientHandleFlyBySettings(const void* payload);

// Forgets the server's handshake and its settings (GameClient::disconnect).
void clientReset();

// The handshake state; turns WAITING into VANILLA once the timeout has passed.
ClientHandshakeState clientState();

// The server's protocol version and capabilities from its welcome (0 when not CLIENT_OPENBF2).
unsigned int clientServerProtocolVersion();
unsigned int clientServerCapabilities();

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_OPENBF2CHANNEL_H
