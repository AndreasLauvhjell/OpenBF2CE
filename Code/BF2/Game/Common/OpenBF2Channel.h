// [CHOSEN, not recovered] The OpenBF2 extension channel: messages between OpenBF2 clients and OpenBF2
// servers that a vanilla peer drops unread. No retail image has it.
//
// This tree carries only what the parachute dead hang needs: the handshake, the server's parachute
// settings and the canopy damage of a rider's parachute. Message ids 9 and 10 and capability bits
// 9 and 10 keep the numbers they have on the BF2CE branch (message ids 1-8 and bits 0-8 are used or
// reserved there), so the wire format stays compatible with builds that add more messages.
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
// connection that announced the matching capability.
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
    MSG_HELLO              = 0,    // client -> server, once after joining: Handshake
    MSG_WELCOME            = 3,    // server -> client, the answer to MSG_HELLO: Handshake
    MSG_PARACHUTE_CANOPY   = 9,    // server -> the rider of a hit parachute: ParachuteCanopy
    MSG_PARACHUTE_SETTINGS = 10    // server -> CAP_PARACHUTE_SETTINGS clients: ParachuteSettingsMessage
};

// Capability bits, announced in MSG_HELLO (what the client can use) and MSG_WELCOME (what the server
// sends now).
enum Capability
{
    CAP_PARACHUTE_CANOPY   = 1u << 9,    // MSG_PARACHUTE_CANOPY
    CAP_PARACHUTE_SETTINGS = 1u << 10    // MSG_PARACHUTE_SETTINGS
};

// "OBF2" read as a little-endian 32-bit value.
const unsigned int  kMagic = 0x3246424Fu;
// The channel protocol version both sides announce.
const unsigned char kProtocolVersion = 1;
const unsigned char kHandshakeVersion = 1;

// MSG_HELLO and MSG_WELCOME payload, 12 bytes.
struct Handshake
{
    unsigned char  version;           // kHandshakeVersion
    unsigned char  protocolVersion;   // the sender's kProtocolVersion
    unsigned short reserved;          // 0
    unsigned int   magic;             // kMagic
    unsigned int   capabilities;      // Capability bits
};

// MSG_PARACHUTE_CANOPY layout version.
const unsigned char kParachuteCanopyVersion = 1;

// MSG_PARACHUTE_CANOPY payload, 4 bytes: how damaged the rider's canopy is, so that the client's own
// parachute sinks like the server's.
struct ParachuteCanopy
{
    unsigned char  version;          // kParachuteCanopyVersion
    unsigned char  damage;           // 0 = whole, 255 = failed
    unsigned short chuteNetworkId;   // networkable id of the parachute
};

// MSG_PARACHUTE_SETTINGS layout version.
const unsigned char kParachuteSettingsVersion = 1;

// MSG_PARACHUTE_SETTINGS payload, 8 bytes: the openbf2.sv.parachute.* settings that change what a
// client shows. Sent after the welcome and on every change.
struct ParachuteSettingsMessage
{
    unsigned char version;           // kParachuteSettingsVersion
    unsigned char deathAnimation;    // 0 or 1
    unsigned char stiffness;         // 0 .. 200
    unsigned char joint;             // 0 or 1
    unsigned char headHang;          // 0 .. 90 degrees
    unsigned char armStiffness;      // 0 .. 200
    unsigned char legStiffness;      // 0 .. 200
    unsigned char reach;             // 0 or 1
};

// ---- Server ----

// Sends the parachute settings to every connection that announced CAP_PARACHUTE_SETTINGS.
void serverParachuteSettingsChanged();

// Sends a canopy state to one connection if it announced CAP_PARACHUTE_CANOPY (GameServer images).
void sendParachuteCanopy(int connectionId, unsigned short chuteNetworkId, float damageFraction);

// Registers / unregisters the server's category 7 listener (GameServer constructor / shutdown).
void serverRegisterListener();
void serverUnregisterListener();

// Forgets a closed connection's handshake (GameServer::closeClientConnection).
void serverForgetConnection(int connectionId);

// The capabilities the client on this connection announced; 0 for a vanilla client, a bot or an
// unknown connection. On the server the connection id is the player id.
unsigned int serverClientCapabilities(int connectionId);

// The capabilities the server announces.
unsigned int serverCapabilities();

// ---- Client ----

// Registers / unregisters the client's category 7 listener (GameClient constructor / shutdown).
void clientRegisterListener();
void clientUnregisterListener();

// Sends the hello to the server (GameClient, after it told the server it is ready).
void clientSendHello();

// A welcome arrived. payload is the 52-byte event buffer.
void clientHandleWelcome(const void* payload);

// The server's parachute settings arrived. payload is the 52-byte event buffer.
void clientHandleParachuteSettings(const void* payload);

// A canopy state arrived. payload is the 52-byte event buffer.
void clientHandleParachuteCanopy(const void* payload);

// Forgets the server's handshake (GameClient::disconnect). A new server's settings replace the values.
void clientReset();

// True once a welcome arrived: the server is an OpenBF2 server.
bool clientServerIsOpenBf2();

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_OPENBF2CHANNEL_H
