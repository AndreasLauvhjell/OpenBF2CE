// Parachute lifecycle and player interaction.

#include "Parachute.h"
#include "../../../Platform/X87Compat.h"
#include "../../../Physics/SoldierContactArithmetic.h"
#include "ExitArithmetic.h"

#include <cmath>

#include "../../../Core/Ids.h"                     // IID_IGameServer + the queryInterface IIDs
#include "../../../Geom/DecalSystem/DecalObjectAccess.h" // canopy bullet holes
#include "../Fx/DecalTemplate.h"                   // m_decal - the renderer decal template
#include "../../../Core/TempParachuteLog.h"      // [TEMP] BF2_LOG_PARACHUTE
#include "../../../IO/Network/INetworkable.h"      // networkable ids
#include "../../../IO/Network/NetworkManager.h"    // clientSetParachuteCanopy
#include "../../../Physics/CanopyPassHook.h"       // projectile sweeps near a chute
#include "../../../Platform/MsvcRand.h"            // the death spiral dice
#include "../../Common/OpenBF2Channel.h"           // canopy state to the rider
#include "../../GameServer/ParachuteSettings.h"    // openbf2.sv.parachute.*
#include "../../IGameLogic.h"                      // playCollisionEffect
#include "../../Main/Game.h"                       // isDedicated
#include "../Projectiles/GenericProjectile.h"      // damageCanopy: the projectile's damage
#include "../../../Core/WeakPtr.h"                 // the raw Ctrl read - PCO's getOccupingPlayer idiom
#include "../../../Scene/Object/ObjectManager.h"   // objectManager->postMessage (+0xD0)
#include "../../../Game/IGame.h"                   // game - the IGameServer query + exitVehicle (+0xA8)
#include "../../../Game/Utility/Vars.h"            // the parachute-debug cvar handle
#include "../../../Animation/BoneAnimation/AnimationSystem.h" // active trigger-message system
#include "../../../Animation/BoneAnimation/RagDoll.h"        // hangDeadSoldier: the shoulder pins
#include "../../../Physics/HeightmapCluster.h"     // terrain clearance in updateAnimationState
#include "../../../Physics/IPhysicsNode.h"         // positional-speed transfers
#include "../../../Physics/Material.h"             // water-physics collision material
#include "../../../Physics/MaterialManager.h"      // material id lookup
#include "../../../Physics/PhysicsUtil.h"          // turnPhysicsOff - init's debug arm
#include "../../../Scene/Object/PlayerManager.h"   // local-human camera capture
#include "../ObjectLayoutAccess.h"                 // raw node/sibling reads used by retail
#include "../Base/FreeCamera.h"                    // detachSoldier's trace target
#include "../GameLogicComp/IArmorGLComp.h"         // getDeadSoldier: isDestroyed
#include "../IPlayer.h"                            // exitVehicle's argument
#include "../TemplateLeaves.h"                     // ParachuteTemplate
#include "Soldier.h"                               // detachSoldier -> enableRagDoll

namespace dice {
namespace hfe {
namespace world {

extern IBase* materialManager;                       // ds:0x8AD2820, Core/Globals.cpp
extern IBase* heightmapCluster;                      // ds:0x8ABAF24, Core/Globals.cpp

// Same mangled world free function as Soldier.cpp's recovered 0x81A3AF0 body. The original
// defining TU is the PCO helper run; this tree currently houses the body beside Soldier.
void reenablePhysicsOnSoldier(IObject* object);

namespace {

// The retail TU's static-init (_0ii_166) caches Vars::getInt("parachute-debug", 0) in a file
// static (ds:0x8AAD5B8, initial 0xFFFFFFFF before init runs); Parachute::init and handleCollision
// read it. Same idiom as GenericProjectileNetworkable.cpp's two cvars.
// The same static-init seeds the gameplay constants at 0x8AAD598..0x8AAD5B4. Two independently
// stored values are both 0.05f; the material branch still selects between them in retail.
int* const g_parachuteDebug = Vars::getInt("parachute-debug", 0);
const float kOpenAnimationHeight = 8.0f;              // / PE dword_8885A0
const float kExitDisableDelay = 0.05f;                // / PE dword_8885A4
const float kCollisionDisableDelay = 0.05f;           // / PE dword_8885A8
const float kCollisionUpThreshold = 0.3f;             // / PE dword_8885AC
// [CHOSEN, not recovered] A chute with a dead soldier that never touches ground collapses after this.
const float kMaxDeadHangTime = 120.0f;
// [CHOSEN, not recovered] After a chute with a hung body touches ground: how long it stays before it
// collapses, and how much of its speed the body keeps when it is let down.
const float kLandedLingerTime = 3.0f;
const float kLandedBodySpeedKeep = 0.2f;

// [CHOSEN, not recovered] The canopy as a projectile sees it, in the chute's frame: a surface curved
// across its width, measured from animatedParachute.skinnedmesh. Its collision material is the cloth
// material the parachute data maps (Parachute.tweak).
const float kCanopyTop = 2.85f;
const float kCanopyDrop = 1.1f;                       // how far the edges hang below the middle
const float kCanopyHalfWidth = 2.65f;
const float kCanopyHalfDepth = 1.65f;
const unsigned int kCanopyMaterial = 10;
// [CHOSEN, not recovered] Sink of a damaged canopy: from the base rate up to base + extra.
const float kBaseSink = 5.0f;
const float kDamagedExtraSink = 10.0f;
const float kSinkAcceleration = 20.0f;
// [CHOSEN, not recovered] The death spiral: ranges rolled per death.
const int kSpinRateMin = 90, kSpinRateSpread = 91;    // degrees per second
const int kSpinBankMin = 25, kSpinBankSpread = 21;    // degrees
const int kSpinSinkMin = 8, kSpinSinkSpread = 7;      // metres per second
const float kSpinRampTime = 2.0f;
const float kSpinForwardSpeed = 6.0f;
// [CHOSEN, not recovered] The shoulders are held where the living soldier's shoulders sit in the seat, in
// the chute's frame. One fixed point for server and client: the pose measured at death can lag behind.
const float kShoulderHeight = -1.83f;
const float kShoulderDepth = 0.30f;
const float kShoulderX[2] = {-0.09f, 0.21f};          // bone 15, bone 31
// The stiffness pulls the hips and the head to these offsets from the shoulders.
const float kHipBelowShoulder = 0.55f;
const float kHipHalfWidth = 0.12f;
const float kHeadAboveShoulder = 0.3f;
// [CHOSEN, not recovered] openbf2.sv.parachute.headhang: the head pull follows the stiffness setting, but
// never drops below this, so that the bent head stays on the face side of the trunk.
const float kHeadHangMinPull = 0.02f;                 // pull per constraint round
const float kDegreesToRadians = 0.01745329252f;
// [CHOSEN, not recovered] A weak pull keeps the arms calm: elbows beside the chest, hands by the hips and
// a little out and forward. Offsets from the shoulder of the same side.
// openbf2.sv.parachute.armstiffness and legstiffness scale this; 0 leaves the limb free.
const float kLimbPull = 0.03f;                        // pull per constraint round at 100
const float kElbowOut = 0.10f;
const float kElbowBelowShoulder = 0.28f;
const float kHandOut = 0.12f;
const float kHandBelowShoulder = 0.52f;
const float kHandForward = 0.10f;
// [CHOSEN, not recovered] Hanging legs: thighs a little forward, shins almost straight down. Degrees.
const float kThighForward = 20.0f;
const float kShinBack = 5.0f;
// [CHOSEN, not recovered] openbf2.sv.parachute.reach: the share of a bone's length that a pin target may ask for.
const float kReachShare = 0.96f;

// Distance between two particles of the ragdoll, or fallback if one of them is missing.
float particleDistance(const anim::RagDoll& ragDoll, int boneA, int boneB, float fallback)
{
    Vec3 a;
    Vec3 b;
    if (!ragDoll.getParticlePosition(boneA, a) || !ragDoll.getParticlePosition(boneB, b))
        return fallback;
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

Vec3 unitVector(float x, float y, float z)
{
    const float length = std::sqrt(x * x + y * y + z * z);
    const Vec3 result = {x / length, y / length, z / length};
    return result;
}
// [CHOSEN, not recovered] openbf2.sv.parachute.joint: the free distance of the joint. Its centre sits that
// far above the shoulders, so that a body at rest hangs at the retail point.
const float kJointSlack = 0.25f;
const float kMaxStiffnessPull = 0.15f;                // pull per constraint round at stiffness 100
// [CHOSEN, not recovered] A landed chute sinks and tips until its canopy lies on the ground; its
// collision hull reaches down to the feet and would otherwise hold it up there.
const float kSettleSpeed = 2.0f;                      // metres per second
const float kSettleRoll = 30.0f;                      // degrees per second
const float kSettleDuration = 2.3f;                   // seconds
const float kLandedPush = 2.0f;                       // metres per second on head and shoulders
// [CHOSEN, not recovered] A client lets a hung body down when the chute is this high above the terrain
// (the server lands a chute on open ground at about 3.4 to 3.7 m, run 20261208-215812).
const float kClientReleaseClearance = 3.5f;           // metres
// [CHOSEN, not recovered] A landed chute is removed when the top of its canopy is this near the terrain.
const float kCanopyGroundGap = 0.5f;                  // metres
// [CHOSEN, not recovered] Touching an object (a tree, a wall, a roof) is a landing only if it stops
// the fall: after this time the chute must have dropped less than this.
const float kTouchCheckTime = 0.4f;                   // seconds
const float kTouchMaxDrop = 1.0f;                     // metres; free flight drops at least 2

// A direction or an offset from the chute's origin, between its frame and the world.
Vec3 toChuteFrame(const Mat4& inv, const Vec3& v)
{
    Vec3 local;
    local.x = inv.m[0] * v.x + inv.m[4] * v.y + inv.m[8] * v.z;
    local.y = inv.m[1] * v.x + inv.m[5] * v.y + inv.m[9] * v.z;
    local.z = inv.m[2] * v.x + inv.m[6] * v.y + inv.m[10] * v.z;
    return local;
}

Vec3 fromChuteFrame(const Mat4& abs, const Vec3& v)
{
    Vec3 world;
    world.x = abs.m[0] * v.x + abs.m[4] * v.y + abs.m[8] * v.z;
    world.y = abs.m[1] * v.x + abs.m[5] * v.y + abs.m[9] * v.z;
    world.z = abs.m[2] * v.x + abs.m[6] * v.y + abs.m[10] * v.z;
    return world;
}

// The first point where the segment a + t * d (t in 0..1) crosses the canopy surface
// y = top - drop * (x / halfWidth)^2 inside its width and depth.
bool crossCanopy(const Vec3& a, const Vec3& d, float& t)
{
    const float k = kCanopyDrop / (kCanopyHalfWidth * kCanopyHalfWidth);
    const float qa = k * d.x * d.x;
    const float qb = d.y + 2.0f * k * a.x * d.x;
    const float qc = a.y - kCanopyTop + k * a.x * a.x;
    float roots[2];
    int count = 0;
    if (std::fabs(qa) < 1.0e-6f)
    {
        if (std::fabs(qb) > 1.0e-6f)
            roots[count++] = -qc / qb;
    }
    else
    {
        const float disc = qb * qb - 4.0f * qa * qc;
        if (disc >= 0.0f)
        {
            const float root = std::sqrt(disc);
            roots[count++] = (-qb - root) / (2.0f * qa);   // qa is positive: this is the smaller one
            roots[count++] = (-qb + root) / (2.0f * qa);
        }
    }
    for (int i = 0; i < count; ++i)
    {
        const float r = roots[i];
        if (r < 0.0f || r > 1.0f)
            continue;
        if (std::fabs(a.x + r * d.x) <= kCanopyHalfWidth && std::fabs(a.z + r * d.z) <= kCanopyHalfDepth)
        {
            t = r;
            return true;
        }
    }
    return false;
}

#if !DEDICATED
// A decal frame on the canopy: row 1 is the surface normal.
Mat4 canopyDecalFrame(const Vec3& point, const Vec3& normal)
{
    const Vec3 helper = {std::fabs(normal.x) < 0.9f ? 1.0f : 0.0f, std::fabs(normal.x) < 0.9f ? 0.0f : 1.0f, 0.0f};
    Vec3 x = {helper.y * normal.z - helper.z * normal.y,
              helper.z * normal.x - helper.x * normal.z,
              helper.x * normal.y - helper.y * normal.x};
    const float length = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
    x.x /= length;
    x.y /= length;
    x.z /= length;
    const Vec3 z = {x.y * normal.z - x.z * normal.y,
                    x.z * normal.x - x.x * normal.z,
                    x.x * normal.y - x.y * normal.x};
    Mat4 frame = Mat4::getIdentity();
    frame.m[0] = x.x;       frame.m[1] = x.y;       frame.m[2] = x.z;
    frame.m[4] = normal.x;  frame.m[5] = normal.y;  frame.m[6] = normal.z;
    frame.m[8] = z.x;       frame.m[9] = z.y;       frame.m[10] = z.z;
    frame.m[12] = point.x;  frame.m[13] = point.y;  frame.m[14] = point.z;
    return frame;
}
#endif

// The holes are fixed in the chute's frame; they go when the canopy changes shape or the object is reused.
void clearCanopyDecals(IObject* chute)
{
    if (void* const decals = chute->getDecalObject())
        geom::decal_object::clear(decals);
}

void canopyPass(IObject* chute, IObject* projectile, const Vec3& start, const Vec3& sweep)
{
    static_cast<Parachute*>(chute)->handleCanopyPass(projectile, start, sweep);
}
// [CHOSEN, not recovered] The ragdoll particles of the two shoulders (bones 15 and 31 in ragDollInit.con).
const int kShoulderBoneLeft = 15;
const int kShoulderBoneRight = 31;

// The raw control-block drop - GenericProjectile.cpp's helper, byte for byte the discipline the
// ELF inlines (refcount at +0, delete on the 1->0 edge).
void dropWeakBlock(void* block)
{
    if (!block)
        return;
    int* refCount = static_cast<int*>(block);
    if ((*refCount)-- == 1)
        ::operator delete(block);
}

template <typename T>
T* weakTarget(int* block)
{
    return block ? reinterpret_cast<typename WeakPtr<T>::Ctrl*>(block)->target : 0;
}

// Assign a typed WeakPtr into the leaf's raw control-block slot with the exact retain-before-drop
// order emitted by both ports. The temporary returned by getWeakPtr releases its own reference
// after this helper returns, leaving the destination's retained reference alive.
void assignWeakBlock(int*& destination, const WeakPtr<IObject>& source)
{
    WeakPtr<IObject>::Ctrl* incoming = source.m_ctrl;
    if (incoming)
        ++incoming->refCount;
    dropWeakBlock(destination);
    destination = reinterpret_cast<int*>(incoming);
}

// [TEMP] [RETIRE-WHEN: parachute-dead-body-verified] One BF2_LOG_PARACHUTE line about a chute.
void logChute(const char* event, IObject* chute, IObject* body, float disableTimer, float hangTime)
{
    if (!tempparachute::enabled())
        return;
    io::INetworkable* const chuteNet = chute->getNetworkable();
    io::INetworkable* const bodyNet = body ? body->getNetworkable() : 0;
    const Vec3 p = chute->getAbsolutePosition();
    const float clearance = p.y - static_cast<IHeightmapCluster*>(heightmapCluster)
                                      ->getHeightInWorldCoords(p.x, p.z);
    Vec3 speed = Vec3::getZero();
    IPhysicsNode* const node =
        static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(chute));
    if (node)
        speed = node->getPositionalSpeed();
    Vec3 bodyPosition = Vec3::getZero();
    if (body)
        bodyPosition = body->getAbsolutePosition();
    tempparachute::line(
        "%s role=%s chute=%u body=%u pos=%.1f/%.1f/%.1f clearance=%.1f speed=%.2f/%.2f/%.2f "
        "bodyPos=%.1f/%.1f/%.1f timer=%.3f hang=%.1f",
        event, game->queryInterface(IID_IGameServer) ? "server" : "client",
        chuteNet ? static_cast<unsigned int>(chuteNet->m_networkableId) : 0u,
        bodyNet ? static_cast<unsigned int>(bodyNet->m_networkableId) : 0u,
        p.x, p.y, p.z, clearance, speed.x, speed.y, speed.z,
        bodyPosition.x, bodyPosition.y, bodyPosition.z, disableTimer, hangTime);
}

} // namespace

// ctor - 0x8194960 (C2), read in full: PlayerControlObject base (the template pointer upcasts -
// ParachuteTemplate : PlayerControlObjectTemplate), the compiler's revectors, then exactly three
// own stores in this order: m_refCount = 1, m_freeCameraWeak = 0, reset(). reset() writes the
// remaining three fields, so the whole 20-byte extension leaves the ctor deterministic.
Parachute::Parachute(const ParachuteTemplate* objectTemplate)
    : PlayerControlObject(objectTemplate)
{
    m_refCount = 1;
    m_freeCameraWeak = 0;
    reset();
}

// D1 - 0x8194xxx, 95 B: drop the weak block, then the base chain (the revectors are the
// compiler's).
// BF2.exe 0x005FDB70; dedicated PE 0x0059A250; ELF D0 0x08195F40.
Parachute::~Parachute()
{
    dropWeakBlock(m_freeCameraWeak);
}

// the quartet, against +0x3BC
void Parachute::addRef()  { ++m_refCount; }
int  Parachute::getRef()  { return m_refCount; }

int Parachute::release()
{
    const int r = --m_refCount;
    if (r == 0)
        delete this;                                  // the ELF's D0 dispatch via vtable +0x18
    return r;
}

// PlayerControlObject::queryInterface's four-interface table verbatim, re-emitted by the
// leaf (Itanium subobjects +0x80 / +0x13C / +0x140; the static_casts are the MSVC equivalents).
void* Parachute::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase || iid == world::IID_IObject)
        return const_cast<Parachute*>(this);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(const_cast<Parachute*>(this));
    if (iid == world::IID_IPlayerControlObject)
        return static_cast<IPlayerControlObject*>(const_cast<Parachute*>(this));
    if (iid == world::IID_IAnimatedBundle)
        return static_cast<IAnimatedBundle*>(const_cast<Parachute*>(this));
    return 0;
}

// init - 0x8194A60, 99 B: post template message 32 to self at a third of a second, run the
// vehicle assembly line, then the debug arm - `parachute-debug 1` turns the fresh chute's physics
// off. 0x3EAAAAAB is float(1/3) rounded-to-nearest; the literal below reproduces the bit pattern.
void Parachute::init()
{
    g_canopyPassHook = &canopyPass;                   // [CHOSEN, not recovered]
    objectManager->postMessage(this, static_cast<TemplateMessage>(32), 0.33333334f);   // +0xD0
    PlayerControlObject::init();
    if (*g_parachuteDebug == 1)
        turnPhysicsOff(this, true);
}

// back to the cache pristine - reset the extension, then the PCO park.
void Parachute::disableCachedObject()
{
    clearCanopyDecals(this);
    releaseHungBody();
    if (m_physicsParked)
        turnPhysicsOn(this, true);                    // [CHOSEN, not recovered] before reuse
    reset();
    PlayerControlObject::disableCachedObject();
}

// the same message-32 post init makes, then the PCO revive.
void Parachute::enableCachedObject()
{
    objectManager->postMessage(this, static_cast<TemplateMessage>(32), 0.33333334f);   // +0xD0
    PlayerControlObject::enableCachedObject();
}

// a pure chain, but the ELF gives the leaf its OWN slot for it. Preserved as an override.
void Parachute::destroy(bool force)
{
    releaseHungBody();                                // [CHOSEN, not recovered]
    PlayerControlObject::destroy(force);
}

// handleUpdate - 0x8194B70, 109 B: the disable countdown. While armed (> 0), tick it down; on the
// crossing, disable() fires and the timer re-arms to -1.0f (off). Collision, exit and exitPlayer
// are the three recovered arming paths.
void Parachute::handleUpdate(float dt, unsigned int flags)
{
    // [CHOSEN, not recovered] A dead soldier hangs until ground contact. Limit that for a chute
    // that gets stuck and never reports one.
    if ((flags & 4u) == 0 && m_disableTimer < 0.0f && game->queryInterface(IID_IGameServer) &&
        getDeadSoldier())
    {
        m_deadHangTime += dt;
        if (m_deadHangTime > kMaxDeadHangTime)
        {
            logChute("hang-limit", this, getDeadSoldier(), m_disableTimer, m_deadHangTime);   // [TEMP]
            m_deadHangTime = 0.0f;
            m_disableTimer = kCollisionDisableDelay;
        }
    }
    // [TEMP] trunk and head of a hung body: 4 lines a second, 10 near the ground and after the landing
    if (m_bodyHung && tempparachute::enabled())
    {
        Soldier* const hung = getDeadSoldier();
        const Vec3& p = getAbsolutePosition();
        const float clearance =
            p.y - static_cast<IHeightmapCluster*>(heightmapCluster)->getHeightInWorldCoords(p.x, p.z);
        const bool landed = m_bodyLanded || m_landState != 0;
        if (hung && hung->m_ragDoll &&
            tempparachute::due(&m_bodyHung, landed || clearance < 15.0f ? 100000 : 250000))
            logNeck(*hung->m_ragDoll, landed ? "landed" : (clearance < 15.0f ? "near" : "air"), clearance);
    }
    // [TEMP] once per second while a dead soldier hangs, on server and client
    if (getDeadSoldier() && tempparachute::due(this))
    {
        logChute("hanging", this, getDeadSoldier(), m_disableTimer, m_deadHangTime);
        if (getDeadSoldier()->m_ragDoll)
        {
            const anim::RagDoll* const ragDoll = getDeadSoldier()->m_ragDoll;
            tempparachute::line("hanging-body hung=%d awake=%d settled=%d pins=%d hip=%.1f/%.1f/%.1f",
                                m_bodyHung ? 1 : 0, ragDoll->m_awake ? 1 : 0, ragDoll->m_settled ? 1 : 0,
                                ragDoll->hasPins() ? 1 : 0,
                                ragDoll->m_position.x, ragDoll->m_position.y, ragDoll->m_position.z);
            // [TEMP] shoulders, elbows and hands in the chute's frame
            const int arm[7] = {15, 31, 16, 32, 19, 34, 47};
            Vec3 at[7];
            for (int i = 0; i < 7; ++i)
            {
                Vec3 position = Vec3::getZero();
                ragDoll->getParticlePosition(arm[i], position);
                const Mat4& absolute = getAbsoluteTransformation();
                const Vec3 offset = {position.x - absolute.m[12], position.y - absolute.m[13],
                                     position.z - absolute.m[14]};
                at[i] = toChuteFrame(getInvAbsoluteTransformation(), offset);
            }
            tempparachute::line("hanging-arms role=%s s15=%.2f/%.2f/%.2f s31=%.2f/%.2f/%.2f e16=%.2f/%.2f/%.2f "
                                "e32=%.2f/%.2f/%.2f h19=%.2f/%.2f/%.2f h34=%.2f/%.2f/%.2f",
                                game->queryInterface(IID_IGameServer) ? "server" : "client",
                                at[0].x, at[0].y, at[0].z, at[1].x, at[1].y, at[1].z, at[2].x, at[2].y, at[2].z,
                                at[3].x, at[3].y, at[3].z, at[4].x, at[4].y, at[4].z, at[5].x, at[5].y, at[5].z);
            // [TEMP] the head against the middle of the shoulders; pitch 0 is upright, positive is forward
            const float headUp = at[6].y - 0.5f * (at[0].y + at[1].y);
            const float headAhead = at[6].z - 0.5f * (at[0].z + at[1].z);
            tempparachute::line("hanging-head role=%s chute=%u set=%d pitch=%.0f up=%.2f ahead=%.2f",
                                game->queryInterface(IID_IGameServer) ? "server" : "client",
                                getNetworkable() ? static_cast<unsigned int>(getNetworkable()->m_networkableId) : 0u,
                                parachute_settings::headHang(),
                                std::atan2(headAhead, headUp) / kDegreesToRadians, headUp, headAhead);
        }
    }

    // [CHOSEN, not recovered] A chute that touched an object either rests on it now or has brushed
    // past and flies on; the next contact starts a new check.
    if ((flags & 4u) == 0 && m_landState == 0 && m_touchTime >= 0.0f &&
        game->queryInterface(IID_IGameServer))
    {
        m_touchTime += dt;
        if (m_touchTime >= kTouchCheckTime)
        {
            const float drop = m_touchHeight - getAbsolutePosition().y;
            m_touchTime = -1.0f;
            if (drop < kTouchMaxDrop)
                m_landState = 1;
            tempparachute::line("touch-check drop=%.2f landed=%d", drop, m_landState != 0 ? 1 : 0);   // [TEMP]
        }
    }

    // [CHOSEN, not recovered] A chute that has touched ground with a hung body lets the body down, stops
    // gliding, and stays on the ground for a while before it collapses.
    if ((flags & 4u) == 0 && m_landState == 1 && game->queryInterface(IID_IGameServer))
    {
        m_landState = 2;
        m_spinDirection = 0;
        enableHandleUpdate(true);                     // the settling below needs updates to continue
        IPhysicsNode* const node =
            static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(this));
        if (node)
        {
            Vec3 speed = node->getPositionalSpeed();
            speed.x = 0.0f;
            speed.z = 0.0f;
            if (speed.y > 0.0f)
                speed.y = 0.0f;
            node->setPositionalSpeed(speed);
        }
        setTriggerMessage(4);                        // canopy down; this also lets the body down
        // A message, not a timer: a chute at rest stops getting updates, a posted message still comes.
        objectManager->postMessage(this, static_cast<TemplateMessage>(33), kLandedLingerTime);
        logChute("landing", this, weakTarget<IObject>(m_occupyingObject), m_disableTimer, m_deadHangTime);   // [TEMP]
    }

    if ((flags & 4u) == 0 && m_landState == 2 && game->queryInterface(IID_IGameServer))
        settleOnGround(dt);

    // [CHOSEN, not recovered] No landing reaches a client's hung body, and the server sinks the landed
    // chute into the ground. The client lets the body down itself when the chute nears the terrain.
    if ((flags & 4u) == 0 && m_bodyHung && !m_bodyLanded && !game->queryInterface(IID_IGameServer))
    {
        const Vec3& p = getAbsolutePosition();
        const float clearance =
            p.y - static_cast<IHeightmapCluster*>(heightmapCluster)->getHeightInWorldCoords(p.x, p.z);
        if (clearance < kClientReleaseClearance)
        {
            tempparachute::line("client-release clearance=%.2f", clearance);   // [TEMP]
            releaseHungBody(true);
        }
    }

    // [CHOSEN, not recovered] The server drives a death spiral; a damaged canopy sinks faster on the
    // server and on the rider's own client.
    if ((flags & 4u) == 0)
    {
        if (game->queryInterface(IID_IGameServer))
            applyDeathSpin(dt);
        applyCanopySink(dt);
    }

    if (m_disableTimer > 0.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 08194BF7..08194C06 tests the live difference after storing the timer.
        const bf2x87::Real timer=bf2x87::sub(bf2x87::wide(m_disableTimer),bf2x87::wide(dt));
        m_disableTimer=bf2x87::store(timer);
        if (bf2x87::greaterEqual(bf2x87::wide(0),timer))
#else
        m_disableTimer -= dt;
        if (m_disableTimer <= 0.0f)
#endif
        {
            disable();
            m_disableTimer = -1.0f;
        }
    }
    PlayerControlObject::handleUpdate(dt, flags);
}

// true - a parachutist may enter another vehicle mid-air (the IPlayerControlObject default
// says false).
bool Parachute::allowEnterOtherVehicle()
{
    return true;
}

// previous <- current, current <- message. replaces AnimatedBundle's animation-system
// forward - the ELF override does NOT chain, so a parachute's trigger messages never reach its
// animation systems. As shipped.
void Parachute::setTriggerMessage(int message)
{
    m_prevTriggerMessage = m_triggerMessage;
    m_triggerMessage = message;

    // [CHOSEN, not recovered] The landed trigger on a chute that holds a hung body lets the body down.
    // The server sets it at ground contact; a client gets it by replication.
    if (message == 4)
    {
        clearCanopyDecals(this);
        if (m_deadAnim)
        {
            Soldier* const seated = getDeadSoldier();
            m_deadAnim = false;
            if (seated)
                hangDeadSoldier(seated);
        }
        if (m_bodyHung)
        {
            releaseHungBody(true);
            parkPhysics();
        }
    }
}

// reset - non-virtual, TU-local in retail: the extension back to pristine. Called by the ctor and
// disableCachedObject; the recovered exit/collision paths arm the timer independently.
void Parachute::reset()
{
    m_disableTimer = -1.0f;
    m_triggerMessage = 0;
    m_prevTriggerMessage = 0;
    dropWeakBlock(m_freeCameraWeak);
    m_freeCameraWeak = 0;
    m_deadHangTime = 0.0f;
    m_bodyHung = false;
    m_bodyLanded = false;
    m_landState = 0;
    m_touchTime = -1.0f;
    m_touchHeight = 0.0f;
    m_canopyDamage = 0.0f;
    m_canopyFraction = 0.0f;
    m_canopyFailed = false;
    m_spinDirection = 0;
    m_spinRate = 0.0f;
    m_spinBank = 0.0f;
    m_spinSink = 0.0f;
    m_spinTime = 0.0f;
    m_spinYaw = 0.0f;
    m_deadAnim = false;
    m_physicsParked = false;
    m_settleTime = 0.0f;
}

// [CHOSEN, not recovered] The occupant object stays set after an explicit exit. A dead soldier is
// first a child of the chute, then a ragdoll held by the harness (m_bodyHung). A living soldier is
// removed from the chute by its exit.
Soldier* Parachute::getDeadSoldier()
{
    if (weakTarget<IPlayer>(m_occupyingPlayer))
        return 0;

    IObject* const occupant = weakTarget<IObject>(m_occupyingObject);
    if (!occupant || occupant->getTemplate()->getClassID() != CID_SoldierTemplate)
        return 0;

    if (!m_bodyHung)
    {
        IObject* const chute = this;
        IObject* parent = occupant->getParent();
        while (parent && parent != chute)
            parent = parent->getParent();
        if (!parent)
            return 0;
    }

    IArmorGLComp* const armor = static_cast<IArmorGLComp*>(occupant->getArmorComponent());
    if (!armor || !armor->isDestroyed())
        return 0;

    return static_cast<Soldier*>(occupant);
}

// [CHOSEN, not recovered] The body leaves the chute's children, so destroying the chute never destroys
// it, and becomes a limp ragdoll. The two shoulder particles are held at the seat point in the chute's
// frame while the rest of the body hangs from them. detachSoldier lets go at landing.
void Parachute::hangDeadSoldier(Soldier* soldier)
{
    IObject* const body = soldier;
    if (IObject* const parent = body->getParent())
        parent->removeChild(body);

    reenablePhysicsOnSoldier(body);
    soldier->m_byte27F[0] = true;
    soldier->enableRagDoll();

    if (soldier->m_ragDoll)
    {
        anim::RagDoll* const ragDoll = soldier->m_ragDoll;
        const Mat4& absolute = getAbsoluteTransformation();
        const Mat4& inverse = getInvAbsoluteTransformation();
        const float pull = kMaxStiffnessPull *
                           static_cast<float>(parachute_settings::stiffness()) / 100.0f;
        const int shoulders[2] = {kShoulderBoneLeft, kShoulderBoneRight};
        const int hips[2] = {1, 6};                   // ragDollInit.con
        const float armPull = kLimbPull * static_cast<float>(parachute_settings::armStiffness()) / 100.0f;
        const float legPull = kLimbPull * static_cast<float>(parachute_settings::legStiffness()) / 100.0f;
        const float slack = parachute_settings::joint() ? kJointSlack : 0.0f;
        const bool reach = parachute_settings::reach() != 0;

        // Move the whole body so that its shoulders start on the seat point; a pin that had to drag them
        // there would throw the body about.
        Vec3 move = Vec3::getZero();
        int found = 0;
        for (int i = 0; i < 2; ++i)
        {
            Vec3 position;
            if (!ragDoll->getParticlePosition(shoulders[i], position))
                continue;
            Vec3 offset;
            offset.x = position.x - absolute.m[12];
            offset.y = position.y - absolute.m[13];
            offset.z = position.z - absolute.m[14];
            const Vec3 local = toChuteFrame(inverse, offset);
            tempparachute::line("attach-shoulder bone=%d local=%.2f/%.2f/%.2f joint=%.2f", shoulders[i], local.x, local.y, local.z, slack);   // [TEMP]
            move.x += kShoulderX[i] - local.x;
            move.y += kShoulderHeight - local.y;
            move.z += kShoulderDepth - local.z;
            ++found;
        }
        if (found != 0)
        {
            const float share = 1.0f / static_cast<float>(found);
            move.x *= share;
            move.y *= share;
            move.z *= share;
            ragDoll->moveBy(fromChuteFrame(absolute, move));
            tempparachute::line("attach-move role=%s move=%.2f/%.2f/%.2f", game->queryInterface(IID_IGameServer) ? "server" : "client", move.x, move.y, move.z);   // [TEMP]
        }
        for (int i = 0; i < 2; ++i)
        {
            const Vec3 local = {kShoulderX[i], kShoulderHeight + slack, kShoulderDepth};
            ragDoll->pinParticleAt(shoulders[i], this, local, 1.0f, slack);
        }
        for (int i = 0; i < 2; ++i)
        {
            Vec3 position;
            if (!ragDoll->getParticlePosition(hips[i], position))
                continue;
            Vec3 offset;
            offset.x = position.x - absolute.m[12];
            offset.y = position.y - absolute.m[13];
            offset.z = position.z - absolute.m[14];
            Vec3 local = toChuteFrame(inverse, offset);
            local.x = local.x < 0.0f ? -kHipHalfWidth : kHipHalfWidth;
            local.y = kShoulderHeight - kHipBelowShoulder;
            local.z = kShoulderDepth;
            if (reach)
            {
                // The hip target sits as far from this shoulder as the body's own trunk is long.
                const float trunk = particleDistance(*ragDoll, shoulders[i], hips[i], 0.0f) * kReachShare;
                const float across = local.x - kShoulderX[i];
                if (trunk * trunk > across * across)
                    local.y = kShoulderHeight - std::sqrt(trunk * trunk - across * across);
                tempparachute::line("reach hip=%d wanted=%.2f trunk=%.2f", hips[i], kHipBelowShoulder, kShoulderHeight - local.y);   // [TEMP]
            }
            ragDoll->pinParticleAt(hips[i], this, local, pull);

            // The leg below this hip, with the body's own thigh and shin lengths.
            const int knee = i == 0 ? 2 : 7;          // ragDollInit.con
            const int foot = i == 0 ? 4 : 9;
            Vec3 kneePosition;
            Vec3 footPosition;
            if (!ragDoll->getParticlePosition(knee, kneePosition) || !ragDoll->getParticlePosition(foot, footPosition))
                continue;
            const float thigh = std::sqrt((kneePosition.x - position.x) * (kneePosition.x - position.x) +
                                          (kneePosition.y - position.y) * (kneePosition.y - position.y) +
                                          (kneePosition.z - position.z) * (kneePosition.z - position.z));
            const float shin = std::sqrt((footPosition.x - kneePosition.x) * (footPosition.x - kneePosition.x) +
                                         (footPosition.y - kneePosition.y) * (footPosition.y - kneePosition.y) +
                                         (footPosition.z - kneePosition.z) * (footPosition.z - kneePosition.z));
            const Vec3 kneeTarget = {local.x, local.y - thigh * std::cos(kThighForward * kDegreesToRadians),
                                     local.z + thigh * std::sin(kThighForward * kDegreesToRadians)};
            const Vec3 footTarget = {local.x, kneeTarget.y - shin * std::cos(kShinBack * kDegreesToRadians),
                                     kneeTarget.z - shin * std::sin(kShinBack * kDegreesToRadians)};
            ragDoll->pinParticleAt(knee, this, kneeTarget, legPull);
            ragDoll->pinParticleAt(foot, this, footTarget, legPull);
        }
        const int headHang = parachute_settings::headHang();
        ragDoll->bendNeck(static_cast<float>(headHang));
        ragDoll->holdLegs(legPull > 0.0f);
        if (headHang > 0)
        {
            // Chin toward the chest: the head turns forward about the middle of the shoulders.
            const float angle = static_cast<float>(headHang) * kDegreesToRadians;
            const Vec3 head = {0.5f * (kShoulderX[0] + kShoulderX[1]),
                               kShoulderHeight + kHeadAboveShoulder * std::cos(angle),
                               kShoulderDepth + kHeadAboveShoulder * std::sin(angle)};
            ragDoll->pinParticleAt(47, this, head, pull > kHeadHangMinPull ? pull : kHeadHangMinPull);
        }
        else
        {
            const Vec3 head = {0.0f, kShoulderHeight + kHeadAboveShoulder, kShoulderDepth};
            ragDoll->pinParticleAt(47, this, head, pull);
        }
        const int elbows[2] = {16, 32};               // ragDollInit.con
        const int hands[2] = {19, 34};
        for (int i = 0; i < 2; ++i)
        {
            const float side = i == 0 ? -1.0f : 1.0f;
            Vec3 elbow = {kShoulderX[i] + side * kElbowOut,
                          kShoulderHeight - kElbowBelowShoulder, kShoulderDepth};
            Vec3 hand = {kShoulderX[i] + side * kHandOut,
                         kShoulderHeight - kHandBelowShoulder, kShoulderDepth + kHandForward};
            if (reach)
            {
                // Same directions, but the body's own upper arm and forearm lengths: the pins can be met.
                const float upper = particleDistance(*ragDoll, shoulders[i], elbows[i], 0.0f) * kReachShare;
                const float fore = particleDistance(*ragDoll, elbows[i], hands[i], 0.0f) * kReachShare;
                if (upper > 0.0f && fore > 0.0f)
                {
                    const Vec3 toElbow = unitVector(side * kElbowOut, -kElbowBelowShoulder, 0.0f);
                    const Vec3 toHand = unitVector(side * (kHandOut - kElbowOut),
                                                   -(kHandBelowShoulder - kElbowBelowShoulder), kHandForward);
                    elbow.x = kShoulderX[i] + toElbow.x * upper;
                    elbow.y = kShoulderHeight + toElbow.y * upper;
                    elbow.z = kShoulderDepth + toElbow.z * upper;
                    hand.x = elbow.x + toHand.x * fore;
                    hand.y = elbow.y + toHand.y * fore;
                    hand.z = elbow.z + toHand.z * fore;
                }
                tempparachute::line("reach arm=%d upper=%.2f fore=%.2f handFromShoulder=%.2f", shoulders[i], upper, fore,   // [TEMP]
                                    std::sqrt((hand.x - kShoulderX[i]) * (hand.x - kShoulderX[i]) +
                                              (hand.y - kShoulderHeight) * (hand.y - kShoulderHeight) +
                                              (hand.z - kShoulderDepth) * (hand.z - kShoulderDepth)));
            }
            ragDoll->pinParticleAt(elbows[i], this, elbow, armPull);
            ragDoll->pinParticleAt(hands[i], this, hand, armPull);
        }
        m_bodyHung = true;
        m_bodyLanded = false;
    }
    tempparachute::line("hang-body ragdoll=%d hung=%d", soldier->m_ragDoll ? 1 : 0, m_bodyHung ? 1 : 0);   // [TEMP]
}

// [TEMP] torso: tilt of hips-to-shoulders in the chute's frame (forward / side, degrees). head: pitch against
// that trunk line, positive toward the face. neck: head to shoulder middle, metres.
void Parachute::logNeck(const anim::RagDoll& ragDoll, const char* state, float clearance)
{
    const int bones[5] = {47, 1, 6, 15, 31};
    Vec3 local[5];
    const Mat4& absolute = getAbsoluteTransformation();
    for (int i = 0; i < 5; ++i)
    {
        Vec3 position = Vec3::getZero();
        if (!ragDoll.getParticlePosition(bones[i], position))
            return;
        const Vec3 offset = {position.x - absolute.m[12], position.y - absolute.m[13],
                             position.z - absolute.m[14]};
        local[i] = toChuteFrame(getInvAbsoluteTransformation(), offset);
    }
    const Vec3 shoulders = {0.5f * (local[3].x + local[4].x), 0.5f * (local[3].y + local[4].y),
                            0.5f * (local[3].z + local[4].z)};
    const Vec3 up = {shoulders.x - 0.5f * (local[1].x + local[2].x),
                     shoulders.y - 0.5f * (local[1].y + local[2].y),
                     shoulders.z - 0.5f * (local[1].z + local[2].z)};
    const Vec3 neck = {local[0].x - shoulders.x, local[0].y - shoulders.y, local[0].z - shoulders.z};
    const float torsoForward = std::atan2(up.z, up.y) / kDegreesToRadians;
    const float torsoSide = std::atan2(up.x, up.y) / kDegreesToRadians;
    const float headPitch = (std::atan2(neck.z, neck.y) - std::atan2(up.z, up.y)) / kDegreesToRadians;
    tempparachute::line("neck role=%s chute=%u state=%s clearance=%.1f set=%d torso=%.0f/%.0f head=%.0f neck=%.2f",
                        game->queryInterface(IID_IGameServer) ? "server" : "client",
                        getNetworkable() ? static_cast<unsigned int>(getNetworkable()->m_networkableId) : 0u, state,
                        clearance, parachute_settings::headHang(), torsoForward, torsoSide, headPitch,
                        std::sqrt(neck.x * neck.x + neck.y * neck.y + neck.z * neck.z));

    // [TEMP] hands, knees and feet from the shoulder middle, in the chute's frame
    const int limbs[6] = {19, 34, 2, 7, 4, 9};
    Vec3 at[6];
    for (int i = 0; i < 6; ++i)
    {
        Vec3 position = Vec3::getZero();
        ragDoll.getParticlePosition(limbs[i], position);
        const Vec3 offset = {position.x - absolute.m[12], position.y - absolute.m[13],
                             position.z - absolute.m[14]};
        const Vec3 inChute = toChuteFrame(getInvAbsoluteTransformation(), offset);
        at[i].x = inChute.x - shoulders.x;
        at[i].y = inChute.y - shoulders.y;
        at[i].z = inChute.z - shoulders.z;
    }
    tempparachute::line("limbs role=%s chute=%u state=%s stiff=%d/%d/%d h19=%.2f/%.2f/%.2f h34=%.2f/%.2f/%.2f "
                        "k2=%.2f/%.2f/%.2f k7=%.2f/%.2f/%.2f f4=%.2f/%.2f/%.2f f9=%.2f/%.2f/%.2f",
                        game->queryInterface(IID_IGameServer) ? "server" : "client",
                        getNetworkable() ? static_cast<unsigned int>(getNetworkable()->m_networkableId) : 0u, state,
                        parachute_settings::stiffness(), parachute_settings::armStiffness(),
                        parachute_settings::legStiffness(), at[0].x, at[0].y, at[0].z, at[1].x, at[1].y, at[1].z,
                        at[2].x, at[2].y, at[2].z, at[3].x, at[3].y, at[3].z, at[4].x, at[4].y, at[4].z,
                        at[5].x, at[5].y, at[5].z);
}

void Parachute::releaseHungBody(bool landing)
{
    if (!m_bodyHung)
        return;
    // With the joint the body stays on it at the landing and folds; it is let go with the chute.
    const bool keepJoint = landing && parachute_settings::joint() != 0;
    if (keepJoint && m_bodyLanded)
        return;
    if (keepJoint)
        m_bodyLanded = true;
    else
        m_bodyHung = false;
    tempparachute::line("let-down landing=%d joint-kept=%d", landing ? 1 : 0, keepJoint ? 1 : 0);   // [TEMP]

    IObject* const body = weakTarget<IObject>(m_occupyingObject);
    if (body && body->getTemplate()->getClassID() == CID_SoldierTemplate)
    {
        Soldier* const soldier = static_cast<Soldier*>(body);
        if (soldier->m_ragDoll && !landing)
            soldier->m_ragDoll->releasePins();
        else if (soldier->m_ragDoll)
        {
            // [CHOSEN, not recovered] Push the upper body forward or back, so that a body whose feet
            // are already down folds instead of standing there.
            Vec3 push = soldier->m_ragDoll->getForward();
            push.y = 0.0f;
            const float length = std::sqrt(push.x * push.x + push.z * push.z);
            const float scale = length > 0.001f
                ? ((bf2crt::rand() & 1) != 0 ? kLandedPush : -kLandedPush) / length : 0.0f;
            push.x *= scale;
            push.z *= scale;
            if (keepJoint)
                soldier->m_ragDoll->releasePulls(kLandedBodySpeedKeep, &push);
            else
                soldier->m_ragDoll->releasePins(kLandedBodySpeedKeep, &push);
        }
    }
}

void Parachute::handleCanopyPass(IObject* projectile, const Vec3& start, const Vec3& sweep)
{
    const Mat4& absolute = getAbsoluteTransformation();
    const Mat4& inverse = getInvAbsoluteTransformation();
    Vec3 offset;
    offset.x = start.x - absolute.m[12];
    offset.y = start.y - absolute.m[13];
    offset.z = start.z - absolute.m[14];
    const Vec3 a = toChuteFrame(inverse, offset);
    const Vec3 d = toChuteFrame(inverse, sweep);

    if (tempparachute::due(&m_canopyDamage))                                   // [TEMP]
        tempparachute::line("canopy-near role=%s chute=%u start=%.2f/%.2f/%.2f sweep=%.2f/%.2f/%.2f decals=%d", game->queryInterface(IID_IGameServer) ? "server" : "client", getNetworkable() ? static_cast<unsigned int>(getNetworkable()->m_networkableId) : 0u, a.x, a.y, a.z, d.x, d.y, d.z, getDecalObject() ? 1 : 0);   // [TEMP]

    float t = 0.0f;
    if (!crossCanopy(a, d, t))
        return;

    Vec3 point;
    point.x = start.x + sweep.x * t;
    point.y = start.y + sweep.y * t;
    point.z = start.z + sweep.z * t;

    // The first sweep can reach back behind the muzzle; a round cannot hit what lies behind its start.
    const Vec3 muzzle = static_cast<GenericProjectile*>(projectile)->getStartPos();
    if ((point.x - muzzle.x) * sweep.x + (point.y - muzzle.y) * sweep.y + (point.z - muzzle.z) * sweep.z < 0.0f)
        return;
    tempparachute::line("canopy-pass role=%s chute=%u local=%.2f/%.2f/%.2f material=%d", game->queryInterface(IID_IGameServer) ? "server" : "client", getNetworkable() ? static_cast<unsigned int>(getNetworkable()->m_networkableId) : 0u, a.x + d.x * t, a.y + d.y * t, a.z + d.z * t, projectile->getMaterial());   // [TEMP]

#if !DEDICATED
    if (!isDedicated())
    {
        // The surface normal, turned toward the shooter's side.
        const float k = kCanopyDrop / (kCanopyHalfWidth * kCanopyHalfWidth);
        Vec3 localNormal;
        localNormal.x = 2.0f * k * (a.x + d.x * t);
        localNormal.y = 1.0f;
        localNormal.z = 0.0f;
        const float length = std::sqrt(localNormal.x * localNormal.x + 1.0f);
        localNormal.x /= length;
        localNormal.y /= length;
        Vec3 normal = fromChuteFrame(absolute, localNormal);
        if (normal.x * sweep.x + normal.y * sweep.y + normal.z * sweep.z > 0.0f)
        {
            normal.x = -normal.x;
            normal.y = -normal.y;
            normal.z = -normal.z;
        }
        const IObjectTemplate* const effect = static_cast<const IObjectTemplate*>(
            static_cast<MaterialManager*>(materialManager)->getEffectTemplate(
                static_cast<unsigned int>(projectile->getMaterial()), kCanopyMaterial, 0));
        if (effect)
        {
            const float speed = std::sqrt(sweep.x * sweep.x + sweep.y * sweep.y + sweep.z * sweep.z);
            const Vec3 travel = {sweep.x / speed, sweep.y / speed, sweep.z / speed};
            gameLogic->playCollisionEffect(point, effect, normal, travel);
        }

        // The hole in the cloth, one decal for each side.
        IObjectTemplate* const decal = static_cast<IObjectTemplate*>(
            static_cast<MaterialManager*>(materialManager)->getDecalTemplate(
                static_cast<unsigned int>(projectile->getMaterial()), kCanopyMaterial, 0));
        if (decal && getDecalObject() && static_cast<DecalTemplate*>(decal)->m_decal)
        {
            const Vec3 back = {-normal.x, -normal.y, -normal.z};
            const Mat4 front = canopyDecalFrame(point, normal);
            const Mat4 rear = canopyDecalFrame(point, back);
            geom::decal_object::add(getDecalObject(), &front, static_cast<DecalTemplate*>(decal)->m_decal,
                                    1.0f, 0, geom::decal_object::flatQuadFace());
            geom::decal_object::add(getDecalObject(), &rear, static_cast<DecalTemplate*>(decal)->m_decal,
                                    1.0f, 0, geom::decal_object::flatQuadFace());
        }
    }
#endif

    if (game->queryInterface(IID_IGameServer))
        damageCanopy(projectile, point);
}

// Damage of one projectile: its own damage scaled by the cloth material's modifier. A rider's own
// team does not damage the rider's canopy. At the limit the chute collapses and whoever or whatever
// hangs in it falls.
void Parachute::damageCanopy(IObject* projectile, const Vec3& point)
{
    const int health = parachute_settings::canopyHealth();
    if (health <= 0 || m_canopyFailed || m_landState != 0)
        return;

    GenericProjectile* const round = static_cast<GenericProjectile*>(projectile);
    IPlayer* const rider = weakTarget<IPlayer>(m_occupyingPlayer);
    IPlayer* const shooter = round->getPlayer();
    if (rider && shooter && shooter != rider && shooter->getTeam() == rider->getTeam())
        return;                                       // team mates not; the rider's own shots count

    const float damage = round->getDamage(point) *
        static_cast<MaterialManager*>(materialManager)->getDamageMod(
            static_cast<unsigned int>(projectile->getMaterial()), kCanopyMaterial);
    if (!(damage > 0.0f))
        return;

    m_canopyDamage += damage;
    setCanopyDamageFraction(m_canopyDamage / static_cast<float>(health));
    tempparachute::line("canopy-damage chute=%u damage=%.1f total=%.1f health=%d fraction=%.2f rider=%d", getNetworkable() ? static_cast<unsigned int>(getNetworkable()->m_networkableId) : 0u, damage, m_canopyDamage, health, m_canopyFraction, rider ? 1 : 0);   // [TEMP]

    if (rider && !rider->getIsAIPlayer() && getNetworkable())
        openbf2_channel::sendParachuteCanopy(rider->getId(), getNetworkable()->m_networkableId,
                                             m_canopyFraction);

    if (m_canopyFraction >= 1.0f)
    {
        m_canopyFailed = true;
        tempparachute::line("canopy-failed chute=%u", getNetworkable() ? static_cast<unsigned int>(getNetworkable()->m_networkableId) : 0u);   // [TEMP]
        m_spinDirection = 0;
        if (m_disableTimer < 0.0f)
            m_disableTimer = kCollisionDisableDelay;   // the normal collapse: the rider is put out
    }
}

void Parachute::setCanopyDamageFraction(float fraction)
{
    m_canopyFraction = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
}

void Parachute::applyCanopySink(float dt)
{
    if (m_canopyFraction <= 0.0f || m_landState != 0 || m_spinDirection != 0)
        return;
    IPhysicsNode* const node =
        static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(this));
    if (!node)
        return;
    const float target = -(kBaseSink + kDamagedExtraSink * m_canopyFraction);
    Vec3 speed = node->getPositionalSpeed();
    if (speed.y <= target)
        return;
    speed.y -= kSinkAcceleration * dt;
    if (speed.y < target)
        speed.y = target;
    node->setPositionalSpeed(speed);
}

void Parachute::rollDeathSpin()
{
    m_spinDirection = 0;
    if (bf2crt::rand() % 100 >= parachute_settings::deathSpinChance())
        return;
    m_spinDirection = (bf2crt::rand() & 1) != 0 ? 1 : -1;
    m_spinRate = static_cast<float>(kSpinRateMin + bf2crt::rand() % kSpinRateSpread);
    m_spinBank = static_cast<float>(kSpinBankMin + bf2crt::rand() % kSpinBankSpread);
    m_spinSink = static_cast<float>(kSpinSinkMin + bf2crt::rand() % kSpinSinkSpread);
    m_spinTime = 0.0f;
    float roll, pitch;
    getRotationZXY(getAbsoluteTransformation(), roll, pitch, m_spinYaw);
    tempparachute::line("spin-roll chute=%u dir=%d rate=%.0f bank=%.0f sink=%.0f yaw=%.0f", getNetworkable() ? static_cast<unsigned int>(getNetworkable()->m_networkableId) : 0u, m_spinDirection, m_spinRate, m_spinBank, m_spinSink, m_spinYaw);   // [TEMP]
}

// The empty chute has no client prediction, so the server sets heading, bank and speed outright and
// every client follows. The steering surfaces and their limits are bypassed.
void Parachute::applyDeathSpin(float dt)
{
    if (m_spinDirection == 0 || !(m_bodyHung || m_deadAnim) || m_landState != 0)
        return;
    IPhysicsNode* const node =
        static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(this));
    if (!node)
        return;

    m_spinTime += dt;
    const float ramp = m_spinTime < kSpinRampTime ? m_spinTime / kSpinRampTime : 1.0f;
    const float side = static_cast<float>(m_spinDirection);
    m_spinYaw += side * m_spinRate * ramp * dt;

    Mat4 transform = Mat4::getIdentity();
    setRotationZXY(transform, side * m_spinBank * ramp, 0.0f, m_spinYaw);
    const Vec3& position = getAbsolutePosition();
    transform.m[12] = position.x;
    transform.m[13] = position.y;
    transform.m[14] = position.z;
    setAbsoluteTransformation(transform);

    float sink = kBaseSink + (m_spinSink - kBaseSink) * ramp;
    const float damagedSink = kBaseSink + kDamagedExtraSink * m_canopyFraction;
    if (damagedSink > sink)
        sink = damagedSink;

    Vec3 speed;
    const float length = std::sqrt(transform.m[8] * transform.m[8] + transform.m[10] * transform.m[10]);
    speed.x = length > 0.001f ? transform.m[8] / length * kSpinForwardSpeed : 0.0f;
    speed.z = length > 0.001f ? transform.m[10] / length * kSpinForwardSpeed : 0.0f;
    speed.y = -sink;
    node->setRotationalSpeed(Vec3::getZero());
    node->setPositionalSpeed(speed);
}

void clientSetParachuteCanopy(unsigned short chuteNetworkId, float damageFraction)
{
    IObject* const object = io::networkManager->getObject(chuteNetworkId);
    tempparachute::line("canopy-state chute=%u fraction=%.2f found=%d", static_cast<unsigned int>(chuteNetworkId), damageFraction, object ? 1 : 0);   // [TEMP]
    if (object && object->getTemplate()->getClassID() == CID_ParachuteTemplate)
        static_cast<Parachute*>(object)->setCanopyDamageFraction(damageFraction);
}

// [CHOSEN, not recovered] The seat's own death animation, made the active trigger so that its looping
// bundle is asked for again on every animation update instead of dropping after one.
void Parachute::loopDeathAnimation()
{
    anim::IAnimationSystem* const system =
        static_cast<anim::IAnimationSystem*>(m_activeAnimationSystem);
    if (system)
        system->setActiveTrigger(std::string("die"), false);
}

void Parachute::parkPhysics()
{
    if (m_physicsParked)
        return;
    turnPhysicsOff(this, true);
    // Physics off also takes the chute out of the normal update; the server still has to sink it.
    if (game->queryInterface(IID_IGameServer))
        setUpdateFrequencyType(static_cast<UpdateFreqencyType>(0));
    m_physicsParked = true;
    m_settleTime = 0.0f;
}

void Parachute::settleOnGround(float dt)
{
    if (!m_physicsParked || m_settleTime >= kSettleDuration)
        return;
    m_settleTime += dt;

    // The chute goes as soon as its canopy lies on the ground.
    {
        const Mat4& absolute = getAbsoluteTransformation();
        const Vec3 up = {0.0f, kCanopyTop, 0.0f};
        const Vec3 offset = fromChuteFrame(absolute, up);
        const Vec3 top = {absolute.m[12] + offset.x, absolute.m[13] + offset.y, absolute.m[14] + offset.z};
        const float gap =
            top.y - static_cast<IHeightmapCluster*>(heightmapCluster)->getHeightInWorldCoords(top.x, top.z);
        if (gap < kCanopyGroundGap)
        {
            tempparachute::line("canopy-down gap=%.2f settle=%.2f", gap, m_settleTime);   // [TEMP]
            m_settleTime = kSettleDuration;
            objectManager->removeAllMessagesTo(this);   // the pending removal and the animation tick
            objectManager->postMessage(this, static_cast<TemplateMessage>(33), 0.0f);
            return;
        }
    }

    float roll;
    float pitch;
    float yaw;
    getRotationZXY(getAbsoluteTransformation(), roll, pitch, yaw);
    Mat4 transform = Mat4::getIdentity();
    setRotationZXY(transform, roll + (roll < 0.0f ? -kSettleRoll : kSettleRoll) * dt, pitch, yaw);
    const Vec3& position = getAbsolutePosition();
    transform.m[12] = position.x;
    transform.m[13] = position.y - kSettleSpeed * dt;
    transform.m[14] = position.z;
    setAbsoluteTransformation(transform);
}

void Parachute::releaseDeadSoldier()
{
    logChute("destroy-on-client", this, getDeadSoldier(), m_disableTimer, m_deadHangTime);   // [TEMP]
    if (getDeadSoldier())
        detachSoldier();
}

// disable - 0x8194C10, 172 B, non-virtual, read in full. Server-only (the IID_IGameServer query
// gates the whole body): kick the occupying player out (exitVehicle, IGame +0xA8, both bools
// true), clear object flags 0x102 (updateFlags, IObject +0x60 - set none, clear bits 1 and 8),
// and post template message 33 to self at a tenth of a second. The ELF reads the occupant control
// block twice (its inlined weak-get, CSE'd); one source-level read is the same access.
void Parachute::disable()
{
    if (!game->queryInterface(IID_IGameServer))
        return;

    IPlayer* occupant = m_occupyingPlayer
        ? reinterpret_cast<WeakPtr<IPlayer>::Ctrl*>(m_occupyingPlayer)->target : 0;   // ctrl +4
    if (occupant)
        game->exitVehicle(occupant, true, true);                                      // +0xA8

    updateFlags(0, 0x102);                                                            // +0x60
    objectManager->postMessage(this, static_cast<TemplateMessage>(33), 0.1f);         // +0xD0
}

// handleCollision - ELF 0x8194CF0, 443 B / PE 0x5997C0, 326 B. On the server, an enabled chute
// collapses only for an upward-facing contact (or a null other object). Flag 8 on the other object
// suppresses the collapse except for a stationary physics-bearing root. The material lookup is
// deliberately retained even though both selected delays are 0.05f in BF2 1.50.
bool Parachute::handleCollision(IObject* other, const Vec3& position, const Vec3& normal,
                                const Vec3& speed, int collisionType, int materialId,
                                CollisionFaceInfo* ownFace, CollisionFaceInfo* otherFace)
{
    typedef object_detail::LayoutAccess L;

    if (game->queryInterface(IID_IGameServer) &&
        m_disableTimer < 0.0f &&
        m_landState == 0 &&                                   // [CHOSEN, not recovered]
        *g_parachuteDebug != 1 &&
        // Both ports materialize the full dot with (0,1,0) only on this final non-null arm; keep
        // the zero products because NaNs in X/Z suppress the comparison in retail too.
#if DEDICATED && !defined(_MSC_VER)
        (!other || bf2x87::greater(bf2x87::add(
            bf2x87::add(bf2x87::mul(bf2x87::wide(0),bf2x87::wide(normal.x)),bf2x87::wide(normal.y)),
            bf2x87::mul(bf2x87::wide(0),bf2x87::wide(normal.z))),bf2x87::wide(kCollisionUpThreshold))))
#else
        (!other || (normal.z * 0.0f + normal.x * 0.0f + normal.y) > kCollisionUpThreshold))
#endif
    {
        bool hasFlag8 = false;
        bool hasRootPhysics = false;
        bool rootIsMoving = false;

        if (other)
        {
            hasFlag8 = (other->getFlags() & 8u) != 0;

            // Asked twice in both ports. The first getRootParent may populate the object's cache;
            // retail then resolves and reads it again for the actual speed dispatch.
            if (L::physicsNode(getRootParent(other)))
            {
                hasRootPhysics = true;
                IPhysicsNode* const rootNode = static_cast<IPhysicsNode*>(
                    L::physicsNode(getRootParent(other)));
                if (rootNode)
                {
                    const Vec3& rootSpeed = rootNode->getPositionalSpeed();
#if DEDICATED && !defined(_MSC_VER)
                    rootIsMoving=bf2x87::greater(drag_arithmetic::root(
                        soldier_contact_arithmetic::squaredXYZ(soldier_contact_arithmetic::load(rootSpeed))),bf2x87::wide(1));
#else
                    rootIsMoving = std::sqrt(rootSpeed.x * rootSpeed.x +
                                             rootSpeed.y * rootSpeed.y +
                                             rootSpeed.z * rootSpeed.z) > 1.0f;
#endif
                }
            }
        }

        if (!hasFlag8 || (hasRootPhysics && !rootIsMoving))
        {
            // [CHOSEN, not recovered] A hung body lands first; the chute collapses later (handleUpdate).
            // Terrain and water are a landing at once, an object only if it then stops the fall.
            bool report = true;                                                     // [TEMP]
            if (m_bodyHung || m_deadAnim)
            {
                if (!other)
                {
                    m_landState = 1;
                    m_touchTime = -1.0f;
                }
                else if (m_touchTime < 0.0f)
                {
                    m_touchTime = 0.0f;
                    m_touchHeight = getAbsolutePosition().y;
                    enableHandleUpdate(true);         // a chute at rest must still finish the check
                }
                else
                {
                    report = false;                                                 // [TEMP]
                }
            }
            else
            {
                Material* const material =
                    static_cast<MaterialManager*>(materialManager)->getMaterialPtr(
                        static_cast<unsigned int>(materialId));
                if (material && material->getHasWaterPhysics() == true)
                    m_disableTimer = kCollisionDisableDelay;
                else
                    m_disableTimer = kExitDisableDelay;
            }

            if (report && getDeadSoldier() && tempparachute::enabled())             // [TEMP]
            {
                logChute("ground-contact", this, getDeadSoldier(), m_disableTimer, m_deadHangTime);
                tempparachute::line("ground-contact normal=%.2f/%.2f/%.2f material=%d other=%s",
                                    normal.x, normal.y, normal.z, materialId,
                                    other ? other->getTemplate()->getName().c_str() : "<none>");
            }
        }
    }

    return PlayerControlObject::handleCollision(other, position, normal, speed,
                                                 collisionType, materialId, ownFace, otherFace);
}

// , 96 B. Message 32 refreshes and re-posts itself before chaining;
// message 33 detaches the body and destroys the chute without chaining.
void Parachute::handleMessage(TemplateMessage message, IPlayer* player, bool remote)
{
    if (message == static_cast<TemplateMessage>(32))
    {
        updateAnimationState();
        objectManager->postMessage(this, static_cast<TemplateMessage>(32), 0.33333334f);
        PlayerControlObject::handleMessage(message, player, remote);
    }
    else if (message == static_cast<TemplateMessage>(33))
    {
        detachSoldier();
        game->destroyObject(this);
    }
    else
    {
        PlayerControlObject::handleMessage(message, player, remote);
    }
}

// , 174 B. The chute inherits the player's team, keeps its current
// translation, and removes pitch/roll: only the negated Y component of getRotationZXY survives.
bool Parachute::enter(IPlayer* player)
{
    if (!PlayerControlObject::enter(player))
        return false;

    setTeam(player->getTeam());

    float zDegrees;
    float xDegrees;
    float yDegrees;
    getRotationZXY(getAbsoluteTransformation(), zDegrees, xDegrees, yDegrees);

    Mat4 transform = Mat4::getIdentity();
    const Vec3& absolutePosition = getAbsolutePosition();
    transform.m[12] = absolutePosition.x;
    transform.m[13] = absolutePosition.y;
    transform.m[14] = absolutePosition.z;

    Mat4 yaw = Mat4::getIdentity();
    setRotateYDeg(yaw, -yDegrees);
    const Mat4 beforeYaw = transform;
    transform.rotMult(beforeYaw, yaw);
    setAbsoluteTransformation(transform);
    return true;
}

// , 208 B. Preserve the released Soldier's exit position and the
// chute's velocity across the base exit, then schedule detachment on a server.
void Parachute::exit()
{
    typedef object_detail::LayoutAccess L;

    IObject* const occupyingObject = weakTarget<IObject>(m_occupyingObject);
    if (occupyingObject)
    {
        const Vec3& p = occupyingObject->getAbsolutePosition();
        m_altExitPosition[0] = p.x;
        m_altExitPosition[1] = p.y;
        m_altExitPosition[2] = p.z;
        _byte20C = true;
    }

    Vec3 positionalSpeed = Vec3::getZero();
    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(this));
    if (node)
        positionalSpeed = node->getPositionalSpeed();

    PlayerControlObject::exit();

    if (occupyingObject)
    {
        IPhysicsNode* const occupantNode =
            static_cast<IPhysicsNode*>(L::physicsNode(occupyingObject));
        if (occupantNode)
            occupantNode->setPositionalSpeed(positionalSpeed);
    }

    if (game->queryInterface(IID_IGameServer))
        objectManager->postMessage(this, static_cast<TemplateMessage>(33), 0.1f);
}

// , 222 B. The local human's free camera is retained for the later
// detachSoldier trace hand-off. No free-camera null guard exists in retail.
void Parachute::exitPlayer()
{
    if (weakTarget<IPlayer>(m_occupyingPlayer) &&
        weakTarget<IPlayer>(m_occupyingPlayer) == playerManager->getLocalHumanPlayer())
    {
        IObject* const freeCamera = weakTarget<IPlayer>(m_occupyingPlayer)->getFreeCamera();
        assignWeakBlock(m_freeCameraWeak, freeCamera->getWeakPtr());
    }

    PlayerControlObject::exitPlayer();

    // [CHOSEN, not recovered] A dead soldier keeps hanging while the chute flies on: no collapse
    // timer and no landed trigger. Ground contact then collapses it through handleCollision.
    // Retail arms the timer here for every explicit exit.
    if (Soldier* const dead = getDeadSoldier())
    {
        // A contact in the same moment as the death has already armed the collapse for a living rider;
        // it would end the hang at once. A failed canopy keeps its timer.
        if (!m_canopyFailed)
            m_disableTimer = -1.0f;
        // openbf2.sv.parachute.deathanimation: stay seated and animated, or hang as a ragdoll.
        if (parachute_settings::deathAnimation() != 0)
        {
            m_deadAnim = true;
            loopDeathAnimation();
        }
        else
        {
            hangDeadSoldier(dead);
        }
        if (game->queryInterface(IID_IGameServer))
            rollDeathSpin();
        tempparachute::line("dead-mode anim=%d stiffness=%d", m_deadAnim ? 1 : 0, parachute_settings::stiffness());   // [TEMP]
        m_deadHangTime = 0.0f;
        updateAnimationState();
        logChute("dead-in-chute", this, getDeadSoldier(), m_disableTimer, m_deadHangTime);   // [TEMP]
        return;
    }
    logChute("exit-player-retail", this, 0, m_disableTimer, m_deadHangTime);              // [TEMP]

    if (m_disableTimer < 0.0f)
        m_disableTimer = kExitDisableDelay;
    setTriggerMessage(4);
    updateAnimationState();
}

// , 302 B. The server chooses the trigger from terrain clearance;
// every build then replaces messages 1/2/4 on the active system and each animated direct child.
// The active system is intentionally unguarded in retail.
void Parachute::updateAnimationState()
{
    if (game->queryInterface(IID_IGameServer))
    {
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 p = getAbsolutePosition();
        const bf2x87::Real height=static_cast<IHeightmapCluster*>(heightmapCluster)
            ->getHeightInWorldCoords(p.x,p.z);
        setTriggerMessage(exit_arithmetic::parachuteTrigger(p.y,height,m_disableTimer,kOpenAnimationHeight));
#else
        const Vec3& p = getAbsolutePosition();
        const float clearance = p.y - static_cast<IHeightmapCluster*>(heightmapCluster)
                                            ->getHeightInWorldCoords(p.x, p.z);
        if (m_disableTimer > 0.0f || m_landState != 0)
            setTriggerMessage(4);
        else if (clearance >= kOpenAnimationHeight)
            setTriggerMessage(1);
        else
            setTriggerMessage(2);
#endif
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0819543B..081954AD reloads the active system after every callback.
    static_cast<anim::IAnimationSystem*>(m_activeAnimationSystem)->clearTriggerMessage(1);
    static_cast<anim::IAnimationSystem*>(m_activeAnimationSystem)->clearTriggerMessage(2);
    static_cast<anim::IAnimationSystem*>(m_activeAnimationSystem)->clearTriggerMessage(4);
    static_cast<anim::IAnimationSystem*>(m_activeAnimationSystem)->setTriggerMessage(static_cast<unsigned int>(m_triggerMessage));
#else
    anim::IAnimationSystem* const animationSystem =
        static_cast<anim::IAnimationSystem*>(m_activeAnimationSystem);
    animationSystem->clearTriggerMessage(1);
    animationSystem->clearTriggerMessage(2);
    animationSystem->clearTriggerMessage(4);
    animationSystem->setTriggerMessage(static_cast<unsigned int>(m_triggerMessage));
#endif

    for (IObject* child = getChild(); child; child = object_detail::LayoutAccess::sibling(child))
    {
        if (child->queryInterface(IID_IAnimatedBundle))
        {
            IAnimatedBundle* const animated = static_cast<IAnimatedBundle*>(
                child->queryInterface(IID_IAnimatedBundle));
            animated->clearTriggerMessage(1);
            animated->clearTriggerMessage(2);
            animated->clearTriggerMessage(4);
            animated->setTriggerMessage(m_triggerMessage);
        }
    }
}

// , 229 B. Turn the carried Soldier back into a world object,
// preserve the chute's velocity, enter ragdoll, and retarget the retained local free camera.
void Parachute::detachSoldier()
{
    typedef object_detail::LayoutAccess L;

    int* const occupyingBlock = m_occupyingObject;
    if (!weakTarget<IObject>(occupyingBlock))
        return;
    IObject* const soldierObject = weakTarget<IObject>(occupyingBlock);

    logChute("detach", this, soldierObject, m_disableTimer, m_deadHangTime);              // [TEMP]

    releaseHungBody();                                        // [CHOSEN, not recovered]

    // [CHOSEN, not recovered] Retail removes the child unconditionally. A hung body is already out.
    if (m_seatParentObject && soldierObject->getParent() == m_seatParentObject)
        m_seatParentObject->removeChild(soldierObject);

    reenablePhysicsOnSoldier(soldierObject);
    Soldier* const soldier = static_cast<Soldier*>(soldierObject);
    soldier->m_byte27F[0] = true;
    soldier->enableRagDoll();

    Vec3 positionalSpeed = Vec3::getZero();
    IPhysicsNode* const chuteNode = static_cast<IPhysicsNode*>(L::physicsNode(this));
    if (chuteNode)
        positionalSpeed = chuteNode->getPositionalSpeed();

    // Both shipped ports reload the weak target after re-enabling physics and entering ragdoll;
    // those callbacks are allowed to mutate the weak block. The reloaded target is intentionally
    // not null-guarded before its physics-node field is read.
    IObject* const currentSoldierObject = weakTarget<IObject>(m_occupyingObject);
    IPhysicsNode* const soldierNode =
        static_cast<IPhysicsNode*>(L::physicsNode(currentSoldierObject));
    if (soldierNode)
        soldierNode->setPositionalSpeed(positionalSpeed);

    // The camera weak target is likewise tested and loaded again for the use, rather than cached.
    if (weakTarget<IObject>(m_freeCameraWeak))
        static_cast<FreeCamera*>(weakTarget<IObject>(m_freeCameraWeak))->setTraceObject(soldierObject);
}

} // namespace world
} // namespace hfe
} // namespace dice
