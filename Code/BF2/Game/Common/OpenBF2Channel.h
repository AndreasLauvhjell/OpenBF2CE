// [CHOSEN, not recovered] The OpenBF2 extension channel: messages between OpenBF2 clients and OpenBF2
// servers that a vanilla peer drops unread. No retail image has it.
//
// This file carries the handshake and the finer axis steps. Other features add their own message
// types and capability bits; ids 1-20 and bits 0-20 are taken, so builds with different feature
// sets stay wire compatible.
//
// Carrier: a PostRemoteEvent in event category 7, in both directions. No retail 1.50 image (BF2.exe,
// bf2_w32ded.exe, the Linux bf2) registers a category 7 handler, and EventManager::postEvent releases
// an event whose category has no handler without dispatching it, so a vanilla client and a vanilla
// server both drop these messages silently. The event id is the message type; the payload (at most
// PostRemoteEvent's 0x34 bytes) starts with a version byte. Unknown types and unknown versions are
// ignored.
//
// Handshake: after joining, an OpenBF2 client sends MSG_HELLO (magic, protocol version, its
// capability bits). An OpenBF2 server answers with MSG_WELCOME (the same layout). A vanilla server
// never answers, so the client keeps retail behaviour.
//
// Finer axis steps: player actions travel outside the event stream, so the client names the first
// input index that uses the new step size (MSG_FINE_AXIS_FROM), a few seconds ahead. Both sides
// apply the same rule to the index of each action.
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
    MSG_HELLO          = 0,   // client -> server, once after joining: Handshake
    MSG_WELCOME        = 3,   // server -> client, the answer to MSG_HELLO: Handshake
    MSG_FINE_AXIS_FROM = 21   // client -> server: FineAxisFrom
};

enum Capability
{
    CAP_FINE_AXIS = 1u << 21  // client: can send finer steps; server: accepts them now
};

// "OBF2" read as a little-endian 32-bit value.
const unsigned int  kMagic = 0x3246424Fu;
const unsigned char kProtocolVersion = 1;
const unsigned char kHandshakeVersion = 1;
const unsigned char kFineAxisVersion = 1;
// Input indices between the announcement and the switch (3 s at 30 ticks), so the reliable message
// reaches the server before the first action it applies to.
const int kFineAxisLeadIndices = 90;

// MSG_HELLO and MSG_WELCOME payload, 12 bytes.
struct Handshake
{
    unsigned char  version;           // kHandshakeVersion
    unsigned char  protocolVersion;   // the sender's kProtocolVersion
    unsigned short reserved;          // 0
    unsigned int   magic;             // kMagic
    unsigned int   capabilities;      // Capability bits
};

// MSG_FINE_AXIS_FROM payload, 8 bytes.
struct FineAxisFrom
{
    unsigned char version;            // kFineAxisVersion
    unsigned char fine;               // 1 = finer steps from firstIndex on, 0 = retail steps
    unsigned char reserved[2];        // 0
    int           firstIndex;         // PlayerAction input index
};

// openbf2.fineMouse (client) and openbf2.sv.fineMouse (server), both default 1. Fine steps need
// both ends to have CAP_FINE_AXIS and both settings on; either can change while connected.
bool clientFineAxisEnabled();
void setClientFineAxisEnabled(bool enabled);
bool serverFineAxisEnabled();
void setServerFineAxisEnabled(bool enabled);
// A listen server's own player: no wire, both settings apply.
bool hostFineAxis();

// ---- Server ----

// GameServer constructor / shutdown.
void serverRegisterListener();
void serverUnregisterListener();
// GameServer::closeClientConnection.
void serverForgetConnection(int connectionId);
// True when the action with this input index from this connection uses finer steps.
bool serverFineAxis(int connectionId, int inputIndex);

// ---- Client ----

// GameClient constructor / shutdown.
void clientRegisterListener();
void clientUnregisterListener();
// Sends the hello (GameClient, after it told the server it is ready). Resets to retail steps.
void clientSendHello();
// Whether the local action with this input index uses finer steps. Call once per sampled action;
// it sends the announcement when the wanted step size changes.
bool clientFineAxis(int inputIndex);

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_OPENBF2CHANNEL_H
