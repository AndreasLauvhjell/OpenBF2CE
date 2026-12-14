// [CHOSEN, not recovered] The OpenBF2 extension channel: messages between OpenBF2 clients and OpenBF2
// servers that a vanilla peer drops unread. No retail image has it.
//
// This file carries the handshake, suppression and the fire-rate messages. Features add their own message types
// and capability bits; the numbers below are taken, so builds with different feature sets stay wire compatible:
//   message ids  1, 6 and capability bits 0, 1, 5, 6: hit registration (server-confirmed hits)
//   message ids  2, 4, 5, 7 and capability bits 2, 3, 4, 7: kill feed details
//   message id   8 and capability bit 8: suppression
//   message ids  15, 16 and capability bits 15, 16: exact fire rate
//   message ids  9-14, 17-20 and capability bits 9-14, 17-20: other OpenBF2 features (not in this tree)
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
    MSG_SUPPRESSION   = 8,   // server -> the suppressed CAP_SUPPRESSION client: SuppressionMessage, on change
    MSG_FIRERATE_SET  = 15,  // server -> CAP_FIRERATE_SET clients: FireRateSetMessage, after the welcome
    MSG_FIRERATE_MODE = 16   // server -> CAP_FIRERATE_MODE clients but the owner: FireRateModeMessage
};

// Capability bits, announced in MSG_HELLO (what the client can use) and MSG_WELCOME (what the server
// sends now).
enum Capability
{
    CAP_NONE = 0,
    CAP_SUPPRESSION      = 1u << 8,  // MSG_SUPPRESSION
    CAP_FIRERATE_SET     = 1u << 15, // MSG_FIRERATE_SET
    CAP_FIRERATE_MODE    = 1u << 16  // MSG_FIRERATE_MODE
};

// "OBF2" read as a little-endian 32-bit value.
const unsigned int  kMagic = 0x3246424Fu;
// The channel protocol version both sides announce.
const unsigned char kProtocolVersion = 1;
const unsigned char kHandshakeVersion = 1;
// A client that got no welcome this long after its hello treats the server as vanilla.
const double kWelcomeTimeoutSeconds = 5.0;

// MSG_SUPPRESSION layout version.
const unsigned char kSuppressionVersion = 1;

// MSG_SUPPRESSION payload, 20 bytes: the victim's own meter (Game/Common/Suppression.h).
struct SuppressionMessage
{
    unsigned char version;             // kSuppressionVersion
    unsigned char reserved[3];         // 0
    float         level;               // meter units now
    float         size;                // the level of full effect, at least 1
    float         lockSeconds;         // seconds the level is still held
    float         reductionPerSecond;  // meter units per second after that
};

// MSG_HELLO and MSG_WELCOME payload, 12 bytes.
struct Handshake
{
    unsigned char  version;           // kHandshakeVersion
    unsigned char  protocolVersion;   // the sender's kProtocolVersion
    unsigned short reserved;          // 0
    unsigned int   magic;             // kMagic
    unsigned int   capabilities;      // Capability bits
};

// MSG_FIRERATE_SET layout version, weapon name size and target codes.
const unsigned char kFireRateSetVersion   = 1;
const int           kFireRateWeaponName   = 44;
const unsigned char kFireRateTargetAll    = 0xFF;   // every mode: the template's roundsPerMinute
const unsigned char kFireRateTargetResetAll = 0xFE; // every weapon back to its loaded rates
const unsigned char kFireRateTargetReset  = 0xFD;   // this weapon back to its loaded rates
const unsigned char kFireRateTargetEntry  = 0x80;   // | n: list entry n (0-based)
                                                    // 0-2: every entry of that mode value

// MSG_FIRERATE_SET payload, 52 bytes: one openbf2.sv.fireRate change (Game/Objects/Weapons/
// FireComponents/FireRateOverrides.h).
struct FireRateSetMessage
{
    unsigned char  version;                          // kFireRateSetVersion
    unsigned char  target;                           // kFireRateTarget* or a mode value 0-2
    unsigned short reserved;                         // 0
    unsigned int   roundsPerMinute;                  // the new rate (unused for the resets)
    char           weapon[kFireRateWeaponName];      // weapon template name, NUL-padded
};

// MSG_FIRERATE_MODE layout version.
const unsigned char kFireRateModeVersion = 1;

// MSG_FIRERATE_MODE payload, 8 bytes: the fire-rate list entry a player's weapon selected, for a
// list that holds one mode twice (the 2-bit retail fire-rate field cannot tell those apart).
struct FireRateModeMessage
{
    unsigned char  version;                          // kFireRateModeVersion
    unsigned char  entry;                            // 0-based list position
    unsigned short playerId;                         // the weapon's player
    unsigned int   weaponTemplateId;                 // the weapon's object template id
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

// Sends a new welcome to every handshaked connection whose announced capabilities no longer match.
void serverCapabilitiesChanged();

// Sends one player's meter to that player, if its connection announced CAP_SUPPRESSION.
void sendSuppression(int connectionId, const SuppressionMessage& message);

// ---- Client ----

enum ClientHandshakeState
{
    CLIENT_NOT_CONNECTED = 0,   // no hello sent on this connection yet
    CLIENT_WAITING       = 1,   // hello sent, no welcome yet
    CLIENT_OPENBF2       = 2,   // welcome received
    CLIENT_VANILLA       = 3    // no welcome within kWelcomeTimeoutSeconds
};

// Registers / unregisters the client's category 7 listener (GameClient constructor / shutdown). The
// listener dispatches the welcome and the fire-rate messages.
void clientRegisterListener();
void clientUnregisterListener();

// Sends the hello to the server (GameClient, after it told the server it is ready).
void clientSendHello();

// A welcome arrived. payload is the 52-byte event buffer.
void clientHandleWelcome(const void* payload);

// Stores a received MSG_SUPPRESSION payload; a listen server calls it for its own player.
void clientHandleSuppression(const void* payload);
// Returns the latest stored meter once; false when nothing new arrived.
bool clientTakeSuppression(SuppressionMessage& out);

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
