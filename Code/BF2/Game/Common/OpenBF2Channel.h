// [CHOSEN, not recovered] The OpenBF2 extension channel: messages between OpenBF2 clients and OpenBF2
// servers that a vanilla peer drops unread. No retail image has it.
//
// This file carries the handshake and the messages of the features in this tree. Features add their own
// message types and capability bits; the numbers below are taken, so builds with different feature
// sets stay wire compatible:
//   message ids  1, 6 and capability bits 0, 1, 5, 6: hit registration (server-confirmed hits)
//   message ids  2, 4, 5, 7 and capability bits 2, 3, 4, 7: kill feed details
//   message id   21         and capability bit  21:         finer axis steps (openbf2.fineMouse)
//   message id   8 / cap 8: suppression; 11 / 11: fly-by; 12, 13 / 12, 13: ricochet
//   test-build only (free in the base): ids 9, 10 / caps 9, 10 parachute; 14 / 14 ragdoll;
//   15, 16 / 15, 16 fire rate; 17 / 17 kill explosion; 18 / 18 covert reload; 19 / 19 recoil;
//   20 / 20 visible deviation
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

// Message types (the PostRemoteEvent event id).
enum MessageType
{
    MSG_HELLO         = 0,   // client -> server, once after joining: Handshake
    MSG_HIT_DETAILS   = 1,   // server -> shooter (and others, CAP_OTHERS_HIT_DETAILS): a projectile
                             //   hit on a soldier, HitDetails
    MSG_KILL_DISTANCE = 2,   // server -> every CAP_KILL_DISTANCE client: KillDistance, before each KilledByEvent
    MSG_WELCOME       = 3,   // server -> client, the answer to MSG_HELLO: Handshake
    MSG_KILL_VEHICLE  = 4,   // server -> every CAP_KILL_VEHICLE client: KillVehicle, before a KilledByEvent
    MSG_KILLFEED_POLICY = 5, // server -> CAP_KILLFEED_POLICY client: KillfeedPolicyMessage, after the welcome
    MSG_REAL_SHOT     = 6,   // server -> every CAP_REAL_SHOTS client but the shooter: RealShot
    MSG_VEHICLE_DESTROYED = 7, // server -> the destroyer: VehicleDestroyed, after that step's kill events
    MSG_PARACHUTE_CANOPY = 9, // server -> the rider of a hit parachute: ParachuteCanopy
    MSG_SUPPRESSION   = 8,   // server -> the suppressed CAP_SUPPRESSION client: SuppressionMessage, on change
    MSG_PARACHUTE_SETTINGS = 10, // server -> CAP_PARACHUTE_SETTINGS clients: ParachuteSettingsMessage
    MSG_RICOCHET_SETTINGS = 12, // server -> CAP_RICOCHET_SETTINGS client: RicochetSettingsMessage, after the welcome
    MSG_FLYBY_SETTINGS = 11,  // server -> CAP_FLYBY_SETTINGS client: FlyBySettingsMessage, after the welcome
    MSG_RICOCHET_SURFACES = 13, // server -> CAP_RICOCHET_SURFACES client: RicochetSurfacesMessage, after the welcome
    MSG_RAGDOLL_SETTINGS = 14, // server -> CAP_RAGDOLL_SETTINGS clients: RagdollSettingsMessage
    MSG_FIRERATE_SET  = 15,  // server -> CAP_FIRERATE_SET clients: FireRateSetMessage, after the welcome
    MSG_FIRERATE_MODE = 16,  // server -> CAP_FIRERATE_MODE clients but the owner: FireRateModeMessage
    MSG_KILL_EXPLOSION = 17, // [CHOSEN, not recovered] server -> every CAP_KILL_EXPLOSION client: KillExplosion,
                             // before a KilledByEvent (ids 8-16 belong to other branches, channel-registry.md)
    MSG_COVERT_RELOAD_SETTINGS = 18, // [CHOSEN, not recovered] server -> CAP_COVERT_RELOAD_SETTINGS clients:
                             // CovertReloadSettingsMessage, after the welcome and on change
    MSG_RECOIL_SETTINGS = 19, // [CHOSEN, not recovered] server -> CAP_RECOIL_SETTINGS clients:
                             // RecoilSettingsMessage, after the welcome and on change
    MSG_DEVIATION_VISIBLE_SETTINGS = 20, // [CHOSEN, not recovered] server -> CAP_DEVIATION_VISIBLE
                             // clients: DeviationVisibleSettingsMessage, after the welcome and on change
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
    CAP_FINE_AXIS = 1u << 21,
    CAP_KILL_DISTANCE = 1u << 2, // MSG_KILL_DISTANCE
    CAP_KILL_VEHICLE  = 1u << 3, // MSG_KILL_VEHICLE
    CAP_KILLFEED_POLICY = 1u << 4, // MSG_KILLFEED_POLICY
    CAP_VEHICLE_DESTROYED = 1u << 7, // MSG_VEHICLE_DESTROYED
    CAP_PARACHUTE_CANOPY = 1u << 9, // MSG_PARACHUTE_CANOPY
    CAP_SUPPRESSION   = 1u << 8, // MSG_SUPPRESSION
    CAP_PARACHUTE_SETTINGS = 1u << 10, // MSG_PARACHUTE_SETTINGS
    CAP_RICOCHET_SETTINGS = 1u << 12, // MSG_RICOCHET_SETTINGS
    CAP_FLYBY_SETTINGS = 1u << 11,  // MSG_FLYBY_SETTINGS
    CAP_RICOCHET_SURFACES = 1u << 13, // MSG_RICOCHET_SURFACES
    CAP_RAGDOLL_SETTINGS = 1u << 14, // MSG_RAGDOLL_SETTINGS
    CAP_FIRERATE_SET     = 1u << 15, // MSG_FIRERATE_SET
    CAP_FIRERATE_MODE    = 1u << 16, // MSG_FIRERATE_MODE
    CAP_KILL_EXPLOSION = 1u << 17,   // [CHOSEN, not recovered] MSG_KILL_EXPLOSION (bits 8-16 belong to other branches)
    CAP_COVERT_RELOAD_SETTINGS = 1u << 18, // [CHOSEN, not recovered] MSG_COVERT_RELOAD_SETTINGS
    CAP_RECOIL_SETTINGS = 1u << 19,    // [CHOSEN, not recovered] MSG_RECOIL_SETTINGS
    CAP_DEVIATION_VISIBLE = 1u << 20   // [CHOSEN, not recovered] MSG_DEVIATION_VISIBLE_SETTINGS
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
// MSG_KILL_DISTANCE layout version.
const unsigned char kKillDistanceVersion = 1;
// [CHOSEN, not recovered] KillDistance::flags bits (META/notes/net/channel-registry.md). A v1 client that does
// not know a bit ignores it. Set only for a bullet (projectile material Bullet_small_arms 38 or
// Bullet_50caliber 39, Common/Material/materialManagerDefine.con).
const unsigned char kKillDistanceWallbang        = 1u << 0;   // the bullet went through a wall (no armor, no water)
const unsigned char kKillDistanceNoScopeReserved = 1u << 1;   // reserved for a no-scope kill; never set
const unsigned char kKillDistanceRicochet        = 1u << 2;   // the bullet ricocheted before the kill
// A stored kill distance older than this is dropped unread (its KilledByEvent never came).
const double kKillDistanceMaxAgeSeconds = 2.0;
// MSG_KILL_VEHICLE layout version.
const unsigned char kKillVehicleVersion = 1;
// KillVehicle::flags: the killing damage hit the victim's vehicle and destroyed it.
const unsigned char kKillVehicleDestroyed = 1u << 0;
// [CHOSEN, not recovered] MSG_KILL_EXPLOSION layout version.
const unsigned char kKillExplosionVersion = 1;
// MSG_KILLFEED_POLICY layout version and its flag bits.
const unsigned char kKillfeedPolicyVersion = 1;
const unsigned char kPolicyHeadshotShow    = 1u << 0;   // openbf2.sv.killfeed.headshot.show
const unsigned char kPolicyVehicleShow     = 1u << 1;   // openbf2.sv.killfeed.destroyedvehicle.show
const unsigned char kPolicyDistanceShow    = 1u << 2;   // openbf2.sv.killfeed.distance.show
const unsigned char kPolicyAllowPersonal   = 1u << 3;   // openbf2.sv.killfeed.allowpersonalkillfeed
// MSG_FLYBY_SETTINGS layout version.
const unsigned char kFlyBySettingsVersion = 1;

// MSG_VEHICLE_DESTROYED layout version and VehicleDestroyed::flags bit.
const unsigned char kVehicleDestroyedVersion     = 1;
const unsigned char kVehicleDestroyedHasDistance = 1u << 0;
// A destroyed vehicle the client's HUD has not read after this long is dropped.
const double kVehicleDestroyedMaxAgeSeconds = 5.0;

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

// MSG_RICOCHET_SETTINGS layout version.
const unsigned char kRicochetSettingsVersion = 1;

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

// MSG_KILL_DISTANCE payload, 8 bytes. Sent to every client that announced CAP_KILL_DISTANCE, in the same
// per-connection event queue and just before the retail KilledByEvent of the same kill, so the client
// holds the distance when its kill feed line is built. Only kills by a projectile carry a distance:
// from the projectile's start position (muzzle, throw or launch point) to the victim's root.
struct KillDistance
{
    unsigned char version;          // kKillDistanceVersion
    unsigned char victimPlayerId;   // KilledByData::victimPlayerId of the same kill
    unsigned char killerPlayerId;   // KilledByData::killerPlayerId of the same kill
    unsigned char flags;            // kKillDistanceWallbang | kKillDistanceRicochet; other bits 0
    float         metres;           // 3D shot distance in metres
};

// MSG_KILL_VEHICLE payload, 8 bytes. Sent like KillDistance, right before the KilledByEvent of a player
// who died because the damage destroyed the vehicle they sat in: the killing hit landed on the vehicle
// itself (not on the soldier) and took its hit points to zero. The client derives the vehicle kind from
// the template.
struct KillVehicle
{
    unsigned char version;          // kKillVehicleVersion
    unsigned char victimPlayerId;   // KilledByData::victimPlayerId of the same kill
    unsigned char killerPlayerId;   // KilledByData::killerPlayerId of the same kill
    unsigned char flags;            // kKillVehicleDestroyed
    unsigned int  templateId;       // object template id of the destroyed vehicle (its root object)
};

// [CHOSEN, not recovered] MSG_KILL_EXPLOSION payload, 8 bytes. Sent like KillDistance, right before the
// KilledByEvent of a player killed by the explosion of a destroyed vehicle (the wreck's own blast, not a
// weapon). The client derives the vehicle kind from the template.
struct KillExplosion
{
    unsigned char version;          // kKillExplosionVersion
    unsigned char victimPlayerId;   // KilledByData::victimPlayerId of the same kill
    unsigned char killerPlayerId;   // KilledByData::killerPlayerId of the same kill
    unsigned char reserved;         // 0
    unsigned int  templateId;       // object template id of the exploding vehicle (its root object)
};

// MSG_KILLFEED_POLICY payload, 16 bytes: the server's openbf2.sv.killfeed.* settings, which the client
// applies as limits on its own openbf2.hud.killfeed.* settings (Game/GameServer/KillfeedPolicy.h). Ranges
// are whole metres by kind: [0] headshot, [1] vehicle, [2] longkill; a maxRange of 0 means no ceiling.
struct KillfeedPolicyMessage
{
    unsigned char  version;         // kKillfeedPolicyVersion
    unsigned char  flags;           // kPolicy* bits
    unsigned short reserved;        // 0
    unsigned short minRange[3];
    unsigned short maxRange[3];
};

// MSG_VEHICLE_DESTROYED payload, 12 bytes. Sent only to the player who destroyed a vehicle with an enemy
// inside, once per vehicle, after the kill events of the same simulation step, so the client's "You
// destroyed" line follows its "You killed" lines.
struct VehicleDestroyed
{
    unsigned char version;          // kVehicleDestroyedVersion
    unsigned char killerPlayerId;   // the player who destroyed it
    unsigned char flags;            // kVehicleDestroyedHasDistance
    unsigned char reserved;         // 0
    unsigned int  templateId;       // object template id of the destroyed vehicle (its root object)
    float         metres;           // 3D shot distance in metres, with kVehicleDestroyedHasDistance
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

// MSG_FLYBY_SETTINGS payload, 4 bytes: the server's openbf2.sv.flyBy.radius, which the client uses for
// the fly-by sphere of its own soldier (Physics/FlyBySettings.h).
struct FlyBySettingsMessage
{
    unsigned char  version;         // kFlyBySettingsVersion
    unsigned char  radius;          // metres, 0 = no fly-by sound
    unsigned short reserved;        // 0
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

// MSG_RAGDOLL_SETTINGS layout version.
const unsigned char kRagdollSettingsVersion = 1;

// MSG_RAGDOLL_SETTINGS payload, 8 bytes: the server's openbf2.sv.ragdoll.* switches, bit numbers as
// in Animation/BoneAnimation/RagDollSettings.h. Both sides simulate the body, so a client uses them.
struct RagdollSettingsMessage
{
    unsigned char  version;          // kRagdollSettingsVersion
    unsigned char  reserved[3];      // 0
    unsigned int   switches;
};

// MSG_RECOIL_SETTINGS layout version.
const unsigned char kRecoilSettingsVersion = 1;

// MSG_RECOIL_SETTINGS payload, 4 bytes: the server's openbf2.sv.recoil.firstFrameKickRestored
// (Core/RecoilSettings.h). The client predicts the recoil of its own soldier with it.
struct RecoilSettingsMessage
{
    unsigned char version;                  // kRecoilSettingsVersion
    unsigned char firstFrameKickRestored;   // 0/1
    unsigned char reserved[2];              // 0
};

// MSG_DEVIATION_VISIBLE_SETTINGS layout version.
const unsigned char kDeviationVisibleSettingsVersion = 2;

// MSG_DEVIATION_VISIBLE_SETTINGS payload, 20 bytes: the server's openbf2.sv.deviation.* values
// (Core/DeviationVisibleSettings.h). The client sways, kicks and predicts its own shots with them.
struct DeviationVisibleSettingsMessage
{
    unsigned char version;          // kDeviationVisibleSettingsVersion
    unsigned char visible;          // 0/1
    unsigned char holdRemovesAll;   // 0/1
    unsigned char ratioPercent;     // openbf2.sv.deviation.ratio in hundredths, 0-100
    float         maxSway;          // degrees, 0 = no cap
    float         swayScale;
    float         kickScale;
    float         kickSmooth;       // seconds
};

// MSG_COVERT_RELOAD_SETTINGS layout version.
const unsigned char kCovertReloadSettingsVersion = 1;

// MSG_COVERT_RELOAD_SETTINGS payload, 8 bytes: the server's openbf2.sv.covertreloadshout* values
// (Game/GameServer/CovertReloadPolicy.h). The client uses them to silence its own reload shout locally
// when the server drops it.
struct CovertReloadSettingsMessage
{
    unsigned char  version;          // kCovertReloadSettingsVersion
    unsigned char  enabled;          // 0/1
    unsigned char  minFriendlies;    // 0-64
    unsigned char  reserved;         // 0
    unsigned short friendlyRadius;   // whole metres, 0-1000
    unsigned short reserved2;        // 0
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

// Sends the ragdoll switches to every connection that announced CAP_RAGDOLL_SETTINGS.
void serverRagdollSettingsChanged();

// Sends the covert reload shout values to every connection that announced CAP_COVERT_RELOAD_SETTINGS.
void serverCovertReloadSettingsChanged();
// Sends the recoil switch to every connection that announced CAP_RECOIL_SETTINGS.
void serverRecoilSettingsChanged();
// Sends the visible deviation values to every connection that announced CAP_DEVIATION_VISIBLE.
void serverDeviationSettingsChanged();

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

// The capabilities the server announces now (from the features' server settings, here
// openbf2.sv.hitConfirmDetails, Game/GameServer/NetTuning.h).
// The capabilities the server announces now (from the kill feed policy, Game/GameServer/KillfeedPolicy.h).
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

// Sends a kill distance to every connection that announced CAP_KILL_DISTANCE (vanilla clients and bots
// get nothing). Called by serverGiveDamage right before it sends the KilledByEvent.
void sendKillDistance(const KillDistance& message);

// Sends a destroyed-vehicle kill to every connection that announced CAP_KILL_VEHICLE. Called by
// serverGiveDamage right before it sends the KilledByEvent.
void sendKillVehicle(const KillVehicle& message);

// [CHOSEN, not recovered] Sends a vehicle explosion kill to every connection that announced CAP_KILL_EXPLOSION
// while openbf2.sv.killfeed.vehicleexplosion.show is 1. Called by serverGiveDamage right before it sends the
// KilledByEvent.
void sendKillExplosion(const KillExplosion& message);

// Queues a destroyed vehicle for the player who destroyed it. Called by serverGiveDamage after the
// occupants' kill events.
void queueVehicleDestroyed(const VehicleDestroyed& message);

// Sends the queued destroyed vehicles. GameServer calls it after each simulation step, so every kill
// event of that step reaches the destroyer first (same per-connection queue).
void serverSendQueuedVehicleDestroyed();

// Re-sends the kill feed policy (killfeed_policy::killfeedPolicy) to every CAP_KILLFEED_POLICY connection.
// Called by the openbf2.sv.killfeed.* setters; a new connection gets it right after its welcome.
void serverKillfeedPolicyChanged();

// Sends one player's meter to that player, if its connection announced CAP_SUPPRESSION.
void sendSuppression(int connectionId, const SuppressionMessage& message);

// Re-sends the ricochet settings to every CAP_RICOCHET_SETTINGS connection. Called by the
// openbf2.sv.ricochet.* setters; a new connection gets them right after its welcome.
void serverRicochetSettingsChanged();
// Re-sends the fly-by radius (flyby::serverRadius) to every CAP_FLYBY_SETTINGS connection. Called by
// the openbf2.sv.flyBy.radius setter; a new connection gets it right after its welcome.
void serverFlyBySettingsChanged();

// Re-sends the surface table to every CAP_RICOCHET_SURFACES connection. Called by
// openbf2.sv.ricochet.material; a new connection gets it right after its welcome.
void serverRicochetSurfacesChanged();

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
// listener dispatches the welcome and the kill feed messages to the functions below.
void clientRegisterListener();
void clientUnregisterListener();

// Sends the hello to the server (GameClient, after it told the server it is ready).
void clientSendHello();

// A welcome arrived. payload is the 52-byte event buffer.
void clientHandleWelcome(const void* payload);

// A kill distance arrived. payload is the 52-byte event buffer.
void clientHandleKillDistance(const void* payload);

// The distance the server sent for this kill (matched by victim and killer id), consumed by the HUD's
// kill handler. False when none is stored: vanilla server, no projectile, or the server setting off.
bool clientTakeKillDistance(unsigned int victimPlayerId, unsigned int killerPlayerId, float& metres);
// The same, also handing back KillDistance::flags (0 when none is stored).
bool clientTakeKillDistance(unsigned int victimPlayerId, unsigned int killerPlayerId, float& metres,
                            unsigned char& flags);

// A destroyed-vehicle kill arrived. payload is the 52-byte buffer.
void clientHandleKillVehicle(const void* payload);

// The vehicle template the server sent for this kill (matched by victim and killer id), consumed by the
// HUD's kill handler. False when none is stored: vanilla server, no vehicle destroyed, or setting off.
bool clientTakeKillVehicle(unsigned int victimPlayerId, unsigned int killerPlayerId, unsigned int& templateId);

// [CHOSEN, not recovered] A vehicle explosion kill arrived. payload is the 52-byte buffer.
void clientHandleKillExplosion(const void* payload);

// The exploding vehicle's template the server sent for this kill (matched by victim and killer id), consumed
// by the HUD's kill handler. False when none is stored: vanilla server, no vehicle explosion, or setting off.
bool clientTakeKillExplosion(unsigned int victimPlayerId, unsigned int killerPlayerId, unsigned int& templateId);

// A vehicle this player destroyed arrived. payload is the 52-byte buffer.
void clientHandleVehicleDestroyed(const void* payload);

// The oldest unread destroyed vehicle, consumed by the HUD's update. False when there is none.
bool clientTakeVehicleDestroyed(VehicleDestroyed& out);

// The server's parachute settings arrived. payload is the 52-byte event buffer.
void clientHandleParachuteSettings(const void* payload);

// The server's ragdoll switches arrived. payload is the 52-byte event buffer.
void clientHandleRagdollSettings(const void* payload);

// The server's covert reload shout values arrived. payload is the 52-byte event buffer.
void clientHandleCovertReloadSettings(const void* payload);
void clientHandleRecoilSettings(const void* payload);
void clientHandleDeviationSettings(const void* payload);

// A canopy state arrived. payload is the 52-byte event buffer.
void clientHandleParachuteCanopy(const void* payload);

// The server's kill feed policy arrived (the client's category 7 listener).
void clientHandleKillfeedPolicy(const void* payload);

// The kill feed policy of this server; false for a vanilla server (the client's own settings apply).
bool clientKillfeedPolicy(KillfeedPolicyMessage& out);

// Stores a received MSG_SUPPRESSION payload; a listen server calls it for its own player.
void clientHandleSuppression(const void* payload);
// Returns the latest stored meter once; false when nothing new arrived.
bool clientTakeSuppression(SuppressionMessage& out);

// The server's ricochet settings arrived. payload is the 52-byte event buffer.
void clientHandleRicochetSettings(const void* payload);
// The server's fly-by radius arrived. payload is the 52-byte event buffer.
void clientHandleFlyBySettings(const void* payload);

// A part of the server's surface table arrived. payload is the 52-byte event buffer.
void clientHandleRicochetSurfaces(const void* payload);

// Forgets the server's handshake and its settings (GameClient::disconnect).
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
