// [CHOSEN, not recovered] The OpenBF2 extension channel: messages between OpenBF2 clients and OpenBF2
// servers that a vanilla peer drops unread. No retail image has it.
//
// This tree carries only the handshake and the ricochet messages (ricochets). Message ids
// 1, 2, 4-11, 14-16 and capability bits 0-11, 14-16 are reserved for other OpenBF2 features, so the wire format stays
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
    MSG_RICOCHET_SETTINGS = 12, // server -> CAP_RICOCHET_SETTINGS client: RicochetSettingsMessage, after the welcome
    MSG_RICOCHET_SURFACES = 13  // server -> CAP_RICOCHET_SURFACES client: RicochetSurfacesMessage, after the welcome
};

// Capability bits, announced in MSG_HELLO (what the client can use) and MSG_WELCOME (what the server
// sends now).
enum Capability
{
    CAP_RICOCHET_SETTINGS = 1u << 12, // MSG_RICOCHET_SETTINGS
    CAP_RICOCHET_SURFACES = 1u << 13  // MSG_RICOCHET_SURFACES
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

// MSG_RICOCHET_SETTINGS layout version.
const unsigned char kRicochetSettingsVersion = 1;

// MSG_RICOCHET_SETTINGS payload, 8 bytes: the server's openbf2.sv.ricochet.* values
// (Game/Objects/Projectiles/RicochetSettings.h).
struct RicochetSettingsMessage
{
    unsigned char  version;                 // kRicochetSettingsVersion
    unsigned char  baseSpeedLoss;           // percent, 0-100
    unsigned short speedLossPerDegree;      // hundredths of a percent per degree, 0-1000
    unsigned short extraDrag;               // 0-500
    unsigned short reserved;                // 0
};

// MSG_RICOCHET_SURFACES layout version, entries per message and flags.
const unsigned char kRicochetSurfacesVersion = 2;   // 2: S-curve rules (critical angle, width) and bullet angle scales
const int           kRicochetSurfacesPerMessage = 6;
const int           kRicochetProjectileCount = 4;    // bullet materials 38-41
const unsigned char kRicochetSurfacesClear = 1;     // the first message of a table: forget the old rules

// One openbf2.sv.ricochet.material rule.
struct RicochetSurfaceEntry
{
    unsigned short material;                // surface material id
    unsigned short criticalTenths;          // tenths of a degree, 0-900: the angle of half the maxChance
    unsigned char  maxChance;               // percent, 0-100
    unsigned char  widthTenths;             // tenths of a degree, 1-255
};

// MSG_RICOCHET_SURFACES payload, 52 bytes: the server's whole surface table in as many messages as it needs.
// Every message carries the bullet angle scales (openbf2.sv.ricochet.projectile).
struct RicochetSurfacesMessage
{
    unsigned char        version;           // kRicochetSurfacesVersion
    unsigned char        flags;             // kRicochetSurfacesClear
    unsigned char        count;             // entries used, 0-6
    unsigned char        reserved;          // 0
    unsigned short       angleScale[kRicochetProjectileCount];   // hundredths, for bullet materials 38-41
    RicochetSurfaceEntry entries[kRicochetSurfacesPerMessage];
    unsigned char        padding[4];        // 0
};

// ---- Server ----

// Sends one extension message to connectionId if it announced capability, or with connectionId -1 to
// every handshaked connection that announced it except skipConnectionId.
void serverSendExtension(int connectionId, unsigned int capability, MessageType type, const void* payload,
                         unsigned int size, int skipConnectionId = -1);

// Re-sends the ricochet settings to every CAP_RICOCHET_SETTINGS connection. Called by the
// openbf2.sv.ricochet.* setters; a new connection gets them right after its welcome.
void serverRicochetSettingsChanged();

// Re-sends the surface table to every CAP_RICOCHET_SURFACES connection. Called by
// openbf2.sv.ricochet.material; a new connection gets it right after its welcome.
void serverRicochetSurfacesChanged();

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

// ---- Client ----

enum ClientHandshakeState
{
    CLIENT_NOT_CONNECTED = 0,   // no hello sent on this connection yet
    CLIENT_WAITING       = 1,   // hello sent, no welcome yet
    CLIENT_OPENBF2       = 2,   // welcome received
    CLIENT_VANILLA       = 3    // no welcome within kWelcomeTimeoutSeconds
};

// Registers / unregisters the client's category 7 listener (GameClient constructor / shutdown). The
// listener dispatches the welcome and the ricochet messages.
void clientRegisterListener();
void clientUnregisterListener();

// Sends the hello to the server (GameClient, after it told the server it is ready).
void clientSendHello();

// The server's ricochet settings arrived. payload is the 52-byte event buffer.
void clientHandleRicochetSettings(const void* payload);

// The server's ricochet surface table (or part of it) arrived. payload is the 52-byte event buffer.
void clientHandleRicochetSurfaces(const void* payload);

// A welcome arrived. payload is the 52-byte event buffer.
void clientHandleWelcome(const void* payload);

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
