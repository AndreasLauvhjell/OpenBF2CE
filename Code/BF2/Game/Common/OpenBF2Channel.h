// [CHOSEN, not recovered] The OpenBF2 extension channel: messages between OpenBF2 clients and OpenBF2
// servers that a vanilla peer drops unread. No retail image has it.
//
// This file carries only the handshake. Features add their own message types and capability bits;
// the numbers below are taken, so builds with different feature sets stay wire compatible:
//   message ids  1, 6 and capability bits 0, 1, 5, 6: hit registration (server-confirmed hits)
//   message ids  2, 4, 5, 7 and capability bits 2, 3, 4, 7: kill feed details
//   message id   21         and capability bit  21:         finer axis steps (openbf2.fineMouse)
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
//
// Finer axis steps: player actions travel outside the event stream, so the client names the first
// input index that uses the new step size (MSG_FINE_AXIS_FROM), a few seconds ahead. Both sides
// apply the same rule to the index of each action.
#ifndef GAME_COMMON_OPENBF2CHANNEL_H
#define GAME_COMMON_OPENBF2CHANNEL_H

#include "../IEventListener.h"
#include "../../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace world { class IPlayer; }
namespace openbf2_channel {

// The event category the channel uses (unused by retail, inside EventManager's handler array).
const EventCategory kCategory = static_cast<EventCategory>(7);

// Message types (the PostRemoteEvent event id). Only the handshake ids are defined here.
enum MessageType
{
    MSG_HELLO         = 0,   // client -> server, once after joining: Handshake
    MSG_HIT_DETAILS   = 1,   // server -> shooter (and others, CAP_OTHERS_HIT_DETAILS): a projectile
                             //   hit on a soldier, HitDetails
    MSG_WELCOME       = 3,   // server -> client, the answer to MSG_HELLO: Handshake
    MSG_REAL_SHOT     = 6,   // server -> every CAP_REAL_SHOTS client but the shooter: RealShot
    MSG_FINE_AXIS_FROM = 21  // client -> server: FineAxisFrom
};

// Capability bits, announced in MSG_HELLO (what the client can use) and MSG_WELCOME (what the server
// sends now). The features define them (see the list at the top of this file).
enum Capability
{
    CAP_NONE = 0,
    CAP_HIT_DETAILS      = 1u << 0, // MSG_HIT_DETAILS for counted hits (the ones with a hit indicator)
    // MSG_HIT_DETAILS also for hits on teammates, which never get a hit indicator. Same payload and
    // version; its own bit so a client that does not hold teammate effects never gets them twice.
    CAP_TEAM_HIT_DETAILS = 1u << 1,
    // MSG_HIT_DETAILS also for the hits of other shooters (bots and remote players; counted hits and
    // hits on teammates), sent to every client that announced it except the shooter. Same payload and
    // version. A client that holds this bit from the server's welcome plays no local blood or flinch
    // for other shooters' projectiles and waits for these messages instead (openbf2.effects.bloodSync 2).
    CAP_OTHERS_HIT_DETAILS = 1u << 5,
    // MSG_REAL_SHOT: the server's own position and velocity of every non-networked projectile another
    // shooter fires near the client. A client that holds this bit from the server's welcome creates
    // no projectiles of its own for other shooters and launches these instead.
    CAP_REAL_SHOTS = 1u << 6,
    // Client: can send finer axis steps. Server: accepts them now.
    CAP_FINE_AXIS = 1u << 21
};

// "OBF2" read as a little-endian 32-bit value.
const unsigned int  kMagic = 0x3246424Fu;
// The channel protocol version both sides announce.
const unsigned char kProtocolVersion = 1;
const unsigned char kHandshakeVersion = 1;
// A client that got no welcome this long after its hello treats the server as vanilla.
const double kWelcomeTimeoutSeconds = 5.0;
// MSG_HIT_DETAILS layout version. Version 2: offset and normal are in the victim's own frame at the
// hit (the lag-compensated transform the server tested), so the client can put them on the model it
// draws now.
const unsigned char kHitDetailsVersion = 2;

// MSG_HELLO and MSG_WELCOME payload, 12 bytes.
struct Handshake
{
    unsigned char  version;           // kHandshakeVersion
    unsigned char  protocolVersion;   // the sender's kProtocolVersion
    unsigned short reserved;          // 0
    unsigned int   magic;             // kMagic
    unsigned int   capabilities;      // Capability bits
};

// MSG_HIT_DETAILS payload, 52 bytes (the PostRemoteEvent limit). Plain data, little-endian as both
// x86 images write it. The impact point and normal are in the victim soldier's local frame (its
// lag-compensated transform at the hit), so the client places the effect on the soldier as it is
// drawn when the message arrives, not where the server rewound it to.
struct HitDetails
{
    unsigned char  version;        // kHitDetailsVersion
    unsigned char  bone;           // the victim armor's last hit bone index (drives the flinch)
    unsigned short victimNetId;    // the victim soldier's networkable id
    float          offset[3];      // impact point in the victim's local frame
    float          normal[3];      // impact normal in the victim's local frame
    float          direction[3];   // projectile direction (unit); also the flinch direction
    int            materialA;      // projectile material
    int            materialB;      // hit soldier material
    int            collisionType;  // MaterialCollisionType of the impact
};

// MSG_REAL_SHOT payload, 32 bytes. One projectile as the server launched it, after its deviation:
// world position and velocity. The client finds the shooter's active weapon with this template id
// and launches the same projectile from it.
struct RealShot
{
    unsigned char  version;            // kRealShotVersion
    unsigned char  reserved;           // 0
    unsigned short shooterId;          // the shooter's player id
    unsigned int   weaponTemplateId;   // the firing weapon's object template id
    float          origin[3];          // world position of the projectile at launch
    float          velocity[3];        // world velocity of the projectile at launch (m/s)
};
const unsigned char kRealShotVersion = 1;

// MSG_FINE_AXIS_FROM payload, 8 bytes.
struct FineAxisFrom
{
    unsigned char version;            // kFineAxisVersion
    unsigned char fine;               // 1 = finer steps from firstIndex on, 0 = retail steps
    unsigned char reserved[2];        // 0
    int           firstIndex;         // PlayerAction input index
};
const unsigned char kFineAxisVersion = 1;

// openbf2.fineMouse (client) and openbf2.sv.fineMouse (server), both default 1. Fine steps need
// both ends to have CAP_FINE_AXIS and both settings on; either can change while connected.
bool clientFineAxisEnabled();
void setClientFineAxisEnabled(bool enabled);
bool serverFineAxisEnabled();
void setServerFineAxisEnabled(bool enabled);
// A listen server's own player: no wire, both settings apply.
bool hostFineAxis();

// ---- Server ----

// Registers / unregisters the server's category 7 listener (GameServer constructor / shutdown).
void serverRegisterListener();
void serverUnregisterListener();

// Forgets a closed connection's handshake (GameServer::closeClientConnection).
void serverForgetConnection(int connectionId);

// The capabilities the client on this connection announced; 0 for a vanilla client, a bot or an
// unknown connection. On the server the connection id is the player id.
unsigned int serverClientCapabilities(int connectionId);

// The capabilities the server announces now (from the features' server settings, here
// openbf2.sv.hitConfirmDetails, Game/GameServer/NetTuning.h).
unsigned int serverCapabilities();

// Sends a new welcome to every handshaked connection whose announced capabilities no longer match.
void serverCapabilitiesChanged();

// True when the action with this input index from this connection uses finer steps.
bool serverFineAxis(int connectionId, int inputIndex);

// The soldier collision test records the lag-compensated transform it hit a soldier with
// (Physics/SoldierResponse.cpp); the hit-details sender reads it back for the same soldier. Only the
// most recent hit is kept; the second function answers null for any other object.
void serverNoteRewoundHit(const void* soldierObject, const Mat4& transform);
const Mat4* serverRewoundHitTransform(const void* soldierObject);

// Sends hit details to the shooter's connection (playerId = the shooter's player id), only when that
// client announced CAP_HIT_DETAILS (and CAP_TEAM_HIT_DETAILS for a hit on a teammate). Bots and
// vanilla clients get nothing.
void sendHitDetails(int playerId, const HitDetails& details, bool teammate);

// Sends hit details to every other connection that announced CAP_OTHERS_HIT_DETAILS (shooterPlayerId
// is skipped: it got them from sendHitDetails), while the server announces CAP_OTHERS_HIT_DETAILS
// (openbf2.sv.hitDetailsToOthers). Bots and vanilla clients get nothing.
void sendHitDetailsToObservers(int shooterPlayerId, const HitDetails& details);

// Sends shot to every connection that announced CAP_REAL_SHOTS except the shooter, whose player is
// within openbf2.sv.realShotsRange of the shot (0 = any distance), while the server announces
// CAP_REAL_SHOTS (openbf2.sv.realShots). Bots and vanilla clients get nothing.
void sendRealShot(const RealShot& shot);

// ---- Client ----

enum ClientHandshakeState
{
    CLIENT_NOT_CONNECTED = 0,   // no hello sent on this connection yet
    CLIENT_WAITING       = 1,   // hello sent, no welcome yet
    CLIENT_OPENBF2       = 2,   // welcome received
    CLIENT_VANILLA       = 3    // no welcome within kWelcomeTimeoutSeconds
};

// Registers / unregisters the client's category 7 listener (GameClient constructor / shutdown). The
// listener dispatches the welcome to the function below, and the hit details and real shots to
// pending_hit_effects (Game/Main/PendingHitEffects.h).
void clientRegisterListener();
void clientUnregisterListener();

// Sends the hello to the server (GameClient, after it told the server it is ready).
void clientSendHello();

// A welcome arrived. payload is the 52-byte event buffer.
void clientHandleWelcome(const void* payload);

// Forgets the server's handshake (GameClient::disconnect).
void clientReset();

// The handshake state; turns WAITING into VANILLA once the timeout has passed.
ClientHandshakeState clientState();

// The server's protocol version and capabilities from its welcome (0 when not CLIENT_OPENBF2).
unsigned int clientServerProtocolVersion();
unsigned int clientServerCapabilities();

// True on a pure client when shooter is another player (remote, or null) and the server's welcome
// announced CAP_REAL_SHOTS: that shooter's non-networked projectiles come from MSG_REAL_SHOT.
bool clientReceivesRealShots(const world::IPlayer* shooter);

// Whether the local action with this input index uses finer steps. Call once per sampled action;
// it sends the announcement when the wanted step size changes.
bool clientFineAxis(int inputIndex);

} // namespace openbf2_channel
} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_OPENBF2CHANNEL_H
