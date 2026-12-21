// Ragdoll simulation, collision response and network state.

#include "RagDoll.h"
#include "RagDollSettings.h"     // [CHOSEN, not recovered] openbf2.ragdoll.* switches
#include "RagDollTemplate.h"
#include "Skeleton.h"
#include "RagDollConstraintArithmetic.h"
#include "RagDollSimulationArithmetic.h"
#include "RagDollSkeletonArithmetic.h"
#include "RagDollAxisArithmetic.h"

#include <cfloat>       // FLT_EPSILON - the inlined Vec3::normalize guard
#include <cmath>        // sqrtf / fabsf
#include <cstdio>
#include <cstdlib>      // abort
#include <cstring>      // [TEMP] strcpy in the corpse log
#include <list>
#include <string>
#include <vector>

#include "../../Core/Ids.h"                        // CID_TriggerableTargetTemplate
#include "../../Game/Utility/Vars.h"               // the rd_* cvar handles
#include "../../Core/RagdollStepSettings.h"         // [CHOSEN, not recovered] openbf2.ragdoll.stepCap
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/GeometryPartAccess.h"
#include "../../Game/Objects/ObjectLayoutAccess.h" // the raw Object offsets the ELF reads
#include "../../Scene/Object/ObjectManager.h"      // objectManager->getObjectsFromGrid
#include "../../Scene/Object/ObjectPredicator.h"   // ObjectFlagPredicator - the predicator's base
#include "../../Physics/ICollisionMesh.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Physics/IResponsePhysics.h"
#include "../../Physics/HeightmapCluster.h"        // IHeightmapCluster + the heightmapCluster global
#include "../../Physics/GeomUtil.h"                // capsuleVsCapsuleCollision
#include "../../Math/LocalBoundingBox.h"
#include "../../Physics/ResponseArithmetic.h"
#include "../../IO/BitStream.h"
#include "../../Core/IBase.h"
#include "../../Core/SmartItf.h"                 // classManager - the DebugRenderer singleton
#include "../../Core/ClassManager.h"
#include "../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants
#include "../../Core/TempRagdollLog.h"       // [TEMP] BF2_LOG_RAGDOLL
#include "../../GeomMisc/DebugRenderer.h"
#include "../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants

namespace dice {

// Terrain collision queries use the shared heightmap cluster.
namespace hfe { namespace world { extern IBase* heightmapCluster; } }


// Requires collision LOD 2, response physics without group 0x10, and all requested object flags.

class RagDollObjectPredicator : public hfe::world::ObjectFlagPredicator
{
public:
    explicit RagDollObjectPredicator(unsigned int flags) : hfe::world::ObjectFlagPredicator(flags) {}
    virtual bool predicate(hfe::world::IObject* object);
};

bool RagDollObjectPredicator::predicate(hfe::world::IObject* object)
{
    typedef hfe::world::object_detail::LayoutAccess L;

    if (!object->hasCollisionLod(2))
        return false;
    hfe::world::IResponsePhysics* const response =
        static_cast<hfe::world::IResponsePhysics*>(L::responsePhysics(object));      // +0x48
    if (!response)
        return false;
    if (response->getCollisionGroups() & 0x10u)
        return false;
    return hfe::world::ObjectFlagPredicator::predicate(object);
}

namespace anim {

namespace {

using hfe::Vars;
using hfe::Vec3;
using hfe::Mat4;


// Cache Vars handles and dereference them at use. The template shares the max-inherit-speed entry.

float* const rd_maxInheritSpeed      = Vars::getFloat("ragdoll-max-inherit-speed", 40.0f);
int*   const rd_netDebug             = Vars::getInt  ("ragdoll_net_debug", 0);
int*   const rd_netBoneEnable        = Vars::getInt  ("ragdoll_net_boneEnable", 15);
float* const rd_netInterpolate       = Vars::getFloat("ragdoll_net_interpolate", 0.1f);
float* const rd_gravityOverTime      = Vars::getFloat("ragdoll_gravityOverTime", 0.5f);
float* const rd_dT                   = Vars::getFloat("ragdoll_dT", 0.011111111f);
// 1/90 second.
float* const rd_slowMotion           = Vars::getFloat("ragdoll_slowMotion", 1.0f);
int*   const rd_enableForce          = Vars::getInt  ("ragdoll_enableForce", 1);
int*   const rd_iterations           = Vars::getInt  ("ragdoll_iterations", 2);
float* const rd_clientMaxUpdateTime  = Vars::getFloat("ragdoll_clientMaxUpdateTime", 0.002f);
float* const rd_sleep                = Vars::getFloat("ragdoll_sleep", 2.5f);
float* const rd_sleepDelta           = Vars::getFloat("ragdoll_sleepDelta", 0.02f);
int*   const rd_useObjectCollision   = Vars::getInt  ("ragdoll_useObjectCollision", 1);
int*   const rd_useCapsuleCollision  = Vars::getInt  ("ragdoll_useCapsuleCollision", 1);
float* const rd_completeCollRadius   = Vars::getFloat("ragdoll_completeCollRadius", 1.5f);
int*   const rd_useLandCollision     = Vars::getInt  ("ragdoll_useLandCollision", 1);
int*   const rd_useConstraints       = Vars::getInt  ("ragdoll_useConstraints", 1);
int*   const rd_useAngularConstraints= Vars::getInt  ("ragdoll_useAngularConstraints", 1);
float* const rd_expRotateForce       = Vars::getFloat("ragdoll_expRotateForce", 13.0f);
float* const rd_boneSize             = Vars::getFloat("ragdoll_boneSize", 0.1f);
float* const rd_kneeBoneSize         = Vars::getFloat("ragdoll_kneeBoneSize", 0.05f);
float* const rd_bodyBoneSize         = Vars::getFloat("ragdoll_bodyBoneSize", 0.12f);
float* const rd_collMid              = Vars::getFloat("ragdoll_collMid", 0.9999f);
float* const rd_legBackAngle         = Vars::getFloat("ragdoll_legBackAngle", -0.1f);
float* const rd_legForwardAngle      = Vars::getFloat("ragdoll_legForwardAngle", 10.0f);
float* const rd_legForwardFactor     = Vars::getFloat("ragdoll_legForwardFactor", 0.0f);
float* const rd_legPointForwardAngle = Vars::getFloat("ragdoll_legPointForwardAngle", 0.5f);
float* const rd_legPointForwardFactor= Vars::getFloat("ragdoll_legPointForwardFactor", 0.01f);
// [CHOSEN, not recovered] Ragdoll step at a simulation rate above 90 Hz. Retail steps the ragdoll
// in fixed ragdoll_dT (1/90 s) steps. At 120 Hz a tick then holds 0 or 1 steps (a 1-1-1-0 beat, a
// double image); off the retail rate, when a tick is shorter than ragdoll_dT, the ragdoll takes one
// step per tick instead. ragdoll_dT keeps its meaning (the step the content is tuned for):
// ragdollStepRatio() = step / ragdoll_dT converts the per-step amounts tuned at that step. Exactly
// ragdoll_dT and 1.0f at 30 Hz.
// [CHOSEN, not recovered] The step never gets shorter than the 120 Hz step (Core/RagdollStepSettings.h,
// openbf2.ragdoll.stepCap): at 240 and 480 Hz the accumulator takes a step every 2nd or 4th tick, so the
// ragdoll behaves as at 120 Hz. Unchanged at 30, 60 and 120 Hz.
inline float ragdollBaseStep()
{
    float step = *rd_dT;
    if (!hfe::tickrate::isRetailRate() && hfe::tickrate::tickSeconds() < step)
    {
        step = hfe::tickrate::tickSeconds();
        const float floorStep = hfe::ragdoll_step_settings::minStepSeconds();
        if (step < floorStep)
            step = floorStep;
    }
    return step;
}
inline float ragdollStepRatio()
{
    return ragdollBaseStep() / *rd_dT;
}

// Leaves unit vectors unchanged, normalizes others, and zeroes vectors with squared length below FLT_EPSILON.
inline void normalizeShipped(Vec3& v)
{
    const float len2 = v.z * v.z + v.y * v.y + v.x * v.x;
    if (fabsf(len2 - 1.0f) >= FLT_EPSILON)
    {
        if (fabsf(len2) >= FLT_EPSILON)
        {
            const float inv = 1.0f / sqrtf(len2);
            v.x *= inv;
            v.y *= inv;
            v.z *= inv;
        }
        else
        {
            v.x = 0.0f;
            v.y = 0.0f;
            v.z = 0.0f;
        }
    }
}

inline void setVec(Vec3& v, float x, float y, float z) { v.x = x; v.y = y; v.z = z; }

// [CHOSEN, not recovered] Vector helpers of the anatomical limits.
inline Vec3 vecAdd(const Vec3& a, const Vec3& b) { Vec3 r; setVec(r, a.x + b.x, a.y + b.y, a.z + b.z); return r; }
inline Vec3 vecSub(const Vec3& a, const Vec3& b) { Vec3 r; setVec(r, a.x - b.x, a.y - b.y, a.z - b.z); return r; }
inline Vec3 vecScale(const Vec3& a, float s)     { Vec3 r; setVec(r, a.x * s, a.y * s, a.z * s); return r; }
inline float vecDot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float vecLength(const Vec3& a)            { return sqrtf(vecDot(a, a)); }
inline Vec3 vecCross(const Vec3& a, const Vec3& b)
{
    Vec3 r;
    setVec(r, a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
    return r;
}
inline float clampf(float v, float low, float high) { return v < low ? low : (v > high ? high : v); }
const float kDegToRad = 0.017453292f;

// A 3x3 matrix as three columns, with the two operations the hip limit needs.
struct Mat3
{
    Vec3 c0, c1, c2;
    Vec3 times(const Vec3& v) const
    {
        return vecAdd(vecAdd(vecScale(c0, v.x), vecScale(c1, v.y)), vecScale(c2, v.z));
    }
    bool invert(Mat3& out) const
    {
        const Vec3 r0 = vecCross(c1, c2);
        const Vec3 r1 = vecCross(c2, c0);
        const Vec3 r2 = vecCross(c0, c1);
        const float det = vecDot(c0, r0);
        if (!(fabsf(det) > 1e-12f))
            return false;
        const float inv = 1.0f / det;
        // r0, r1, r2 are the rows of the inverse.
        setVec(out.c0, r0.x * inv, r1.x * inv, r2.x * inv);
        setVec(out.c1, r0.y * inv, r1.y * inv, r2.y * inv);
        setVec(out.c2, r0.z * inv, r1.z * inv, r2.z * inv);
        return true;
    }
};

// The kinematic radius used by the two Particle constructors and RagDollTemplate::addParticle.
inline float defaultBoneSize() { return *rd_boneSize; }

}
std::vector<hfe::world::IObject*> RagDoll::m_objects;


// [CHOSEN, not recovered] Zeroes collision/padding bytes for deterministic copies.
// Collision checking resets m_collided before reading it.

RagDoll::Particle::Particle()
{
    setVec(m_position, 0.0f, 0.0f, 0.0f);
    setVec(m_oldPosition, 0.0f, 0.0f, 0.0f);
    setVec(m_acceleration, 0.0f, 0.0f, 0.0f);
    setVec(m_lastMove, 0.0f, 0.0f, 0.0f);
    setVec(m_netPosition, 0.0f, 0.0f, 0.0f);
    setVec(m_force, 0.0f, 0.0f, 0.0f);
    m_bone = -1;
    m_mass = 1.0f;
    m_size = defaultBoneSize();
    m_netControlled = false;
    m_collided = false;
    m_byte56 = false;
    m_byte57 = false;
}

RagDoll::Particle::Particle(const Vec3& position, int bone, float mass, float size)
{
    m_position    = position;
    m_oldPosition = position;
    setVec(m_acceleration, 0.0f, 0.0f, 0.0f);
    setVec(m_lastMove, 0.0f, 0.0f, 0.0f);
    setVec(m_netPosition, 0.0f, 0.0f, 0.0f);
    setVec(m_force, 0.0f, 0.0f, 0.0f);
    m_bone = bone;
    m_mass = mass;
    m_size = size;
    m_netControlled = false;
    m_collided = false;
    m_byte56 = false;
    m_byte57 = false;
}


// Starts collision debounce at twice its threshold so the first impact can fire immediately, then wakes.
// [CHOSEN, not recovered] Uninitialized skeleton, collision, and padding fields are zeroed.

RagDoll::RagDoll(RagDollTemplate& templ)
{
    m_byte00 = false;
    m_template = &templ;
    m_skeleton = 0;
    m_forceApplied = false;
    m_awake = true;
    m_byte1A = false;
    m_byte1B = false;
    setVec(m_position, 0.0f, 0.0f, 0.0f);
    setVec(m_vec28, 0.0f, 0.0f, 0.0f);
    m_sleepTimer = 0.0f;
    m_particleCollision.m_strength = 0.0f;
    m_particleCollision.m_material = 0;
    m_hasCollision = false;
    m_byte41 = false;
    m_byte42 = false;
    m_byte43 = false;
    m_collisionTimer = 2.0f * templ.m_particleCollisionCriteria2;
    m_stepAccumulator = 0.0f;
    m_gravityOverTime = *rd_gravityOverTime;
    // [CHOSEN, not recovered] SW_WORLD_GRAVITY: weaker gravity with a long ramp looks like floating.
    if (ragdoll_settings::enabled(ragdoll_settings::SW_WORLD_GRAVITY)
        && ragdoll_settings::tuning().gravityRamp < m_gravityOverTime)
        m_gravityOverTime = ragdoll_settings::tuning().gravityRamp;
    m_gravityTime = 0.0f;
    m_updateMode = 0;
    m_clientTimer = 0.0f;
    m_exited = false;
    m_isClient = false;
    m_firstNetState = true;
    m_settled = false;
    m_tempCorpse = TempCorpse();   // [TEMP]
    m_tempLogAge = 0.0f;           // [TEMP]
    m_tempLogNext = 0.0f;          // [TEMP]
    m_solveStep = ragdollBaseStep();
    m_lastStep = 0.0f;
    m_muscleAge = 0.0f;
    m_muscleOn = false;
    m_headHit = true;
    m_deathKind = DEATH_NONE;
    m_deathBone = -1;
    m_deathAge = 0.0f;
    m_deathRunning = false;
    m_deathCrouched = false;
    setVec(m_deathDir, 0.0f, 0.0f, 0.0f);
    setVec(m_deathRun, 0.0f, 0.0f, 0.0f);
    m_age = 0.0f;
    m_touching = 0;
    m_ignoreObject = hfe::WeakPtr<hfe::world::IObject>();
    m_ignoreTime = 0.0f;
    m_neckBent = false;                              // [CHOSEN, not recovered]
    m_neckEase = 0.0f;
    m_legsHeld = false;                              // [CHOSEN, not recovered]
    m_neckLength[0] = 0.0f;
    m_neckLength[1] = 0.0f;
    wakeUp();
}

// (D1, 104 B): unregister from the template, then the particle vector frees itself.
RagDoll::~RagDoll()
{
    tempCorpseEnd("deleted");                      // [TEMP]
    m_template->removeInstance(this);
}

bool RagDoll::countsAsHeadHit() const
{
    return m_headHit || !ragdoll_settings::enabled(ragdoll_settings::SW_MUSCLE_HEAD_ONLY);
}

void RagDoll::wakeUp()
{
    m_sleepTimer = *rd_sleep;
    if (!m_awake)
        m_awake = true;
}


// Applies force once. A negative bone distributes front-hit forces across the body.
// Preserve per-particle reads of rd_expRotateForce.

void RagDoll::addForce(int bone, const Vec3& force)
{
    if (!*rd_enableForce)
        return;
    if (m_forceApplied)
        return;
    m_forceApplied = true;
    std::strcpy(m_tempCorpse.forceKind, "force");   // [TEMP]
    m_tempCorpse.forceBone = bone;                  // [TEMP]
    m_tempCorpse.forceLen = vecLength(force);       // [TEMP]
    m_tempCorpse.forceAge = m_tempLogAge;           // [TEMP]
    wakeUp();
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08341B7C..08341B91 snapshots the supplied force before any particle writes.
    const Vec3 supplied=force;
#endif
    // [CHOSEN, not recovered] a blast or a head hit leaves no muscle
    if (bone < 0)
        endMuscle("blast");
    else if (bone == 47 && countsAsHeadHit())
        endMuscle("head");

    if (bone < 0)
    {
        // [CHOSEN, not recovered] SW_WORLD_GRAVITY: a throw carries as far as speed^2 / gravity, so the
        // blast is scaled to keep the distance it has with the ragdoll's own gravity.
        float blastScale = 1.0f;
        if (useWorldGravity() && m_template->m_gravity < 0.0f)
            blastScale = sqrtf(ragdoll_settings::tuning().worldGravity / -m_template->m_gravity);
        Vec3 forward = getForward();
        const float scale = *rd_expRotateForce * blastScale;
        const float bx = forward.x * scale;
        const float by = forward.y * scale;
        const float bz = forward.z * scale;
        for (size_t i = 0; i < m_particles.size(); ++i)
        {
            Particle& p = m_particles[i];
            // [CHOSEN, not recovered] 1 unless the masses are remapped: the force follows the mass, so
            // every particle keeps the acceleration the retail masses give it.
            const float massShare = p.m_mass / m_template->m_particles[i].m_mass;
            const int b = p.m_bone;
            if (b == 4 || b == 9 || b == 2 || b == 7 || b == 1 || b == 6)
            {
                p.m_force.x -= bx * massShare;
                p.m_force.y -= by * massShare;
                p.m_force.z -= bz * massShare;
            }
            else
            {
#if DEDICATED && !defined(_MSC_VER)
                const float s = *rd_expRotateForce;
                // 08341C80..08341CBB: only the X product stays live through addition.
                using namespace bf2x87;
                const Real x=mul(wide(supplied.x),wide(s));
                const float y=store(mul(wide(supplied.y),wide(s))),z=store(mul(wide(s),wide(supplied.z)));
                store(x);
                p.m_force.x=store(add(x,wide(p.m_force.x)));
                p.m_force.y=store(add(wide(y),wide(p.m_force.y)));
                p.m_force.z=store(add(wide(z),wide(p.m_force.z)));
#else
                const float s = scale * massShare;
                p.m_force.x += force.x * s;
                p.m_force.y += force.y * s;
                p.m_force.z += force.z * s;
#endif
            }
        }
        return;
    }

    const int index = m_template->findParticleIndex(bone);
    if (index >= 0)
    {
        Particle& p = m_particles[index];
        const float massShare = p.m_mass / m_template->m_particles[index].m_mass;   // [CHOSEN] as above
        p.m_force.x += force.x * massShare;
        p.m_force.y += force.y * massShare;
        p.m_force.z += force.z * massShare;
    }
}

// [CHOSEN, not recovered] Retail applies rd_hitForce (9000) to the one hit particle for one step,
// which throws that limb at tens of m/s and the whole body at a few m/s. This gives the hit particle a
// set speed change instead, and its neighbours half of it. In the averaged integrator a speed change
// goes into both the history position and m_lastMove.
void RagDoll::addDeathKick(int bone, const Vec3& speed)
{
    if (!*rd_enableForce)
        return;
    if (m_forceApplied)
        return;
    m_forceApplied = true;
    std::strcpy(m_tempCorpse.forceKind, "kick");    // [TEMP]
    m_tempCorpse.forceBone = bone;                  // [TEMP]
    m_tempCorpse.forceLen = vecLength(speed);       // [TEMP]
    m_tempCorpse.forceAge = m_tempLogAge;           // [TEMP]
    wakeUp();
    if (bone == 47 && countsAsHeadHit())
        endMuscle("head");

    // The bones triggerDieAnimation can name, each with the particles next to it.
    static const struct { int bone; int next[3]; } kNeighbours[] = {
        { 47, { 15, 31, -1 } }, { 15, { 47, 31, 16 } }, { 31, { 47, 15, 32 } },
        { 1, { 6, 2, -1 } },    { 6, { 1, 7, -1 } },    { 2, { 1, 4, -1 } },
        { 7, { 6, 9, -1 } },    { 16, { 15, 19, -1 } }, { 32, { 31, 34, -1 } }
    };
    int targets[4] = { bone, -1, -1, -1 };
    for (size_t n = 0; n < sizeof(kNeighbours) / sizeof(kNeighbours[0]); ++n)
        if (kNeighbours[n].bone == bone)
            for (int j = 0; j < 3; ++j)
                targets[j + 1] = kNeighbours[n].next[j];

    const float step = ragdollBaseStep();
    for (int j = 0; j < 4; ++j)
    {
        if (targets[j] < 0)
            continue;
        const int index = m_template->findParticleIndex(targets[j]);
        if (index < 0)
            continue;
        const float scale = (j == 0 ? 1.0f : 0.5f) * step;
        Particle& p = m_particles[index];
        p.m_oldPosition.x -= speed.x * scale;
        p.m_oldPosition.y -= speed.y * scale;
        p.m_oldPosition.z -= speed.z * scale;
        p.m_lastMove.x += speed.x * scale;
        p.m_lastMove.y += speed.y * scale;
        p.m_lastMove.z += speed.z * scale;
    }

    hfe::tempragdoll::line("kick rd=%p client=%d bone=%d speed=%.2f,%.2f,%.2f step=%.6f",   // [TEMP]
                           static_cast<void*>(this), m_isClient ? 1 : 0, bone,
                           speed.x, speed.y, speed.z, step);
}

// [CHOSEN, not recovered] Retail has no damping, so limbs keep swinging until they hit something.
// This removes the share k of each particle's step displacement relative to the mass-weighted mean,
// from both the history position and m_lastMove; the body's mean speed, and so its fall, is untouched.
// k = 1 - exp(-rate x step) gives the same loss per second at any step length. Particles a client
// takes from the network are left alone.
void RagDoll::dampRelativeMotion(float step)
{
    const float rate = ragdoll_settings::enabled(ragdoll_settings::SW_DAMPING)
                           ? ragdoll_settings::tuning().damping : 0.0f;
    if (rate <= 0.0f)
        return;

    Vec3 mean;
    setVec(mean, 0.0f, 0.0f, 0.0f);
    float mass = 0.0f;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const Particle& p = m_particles[i];
        mean.x += (p.m_position.x - p.m_oldPosition.x) * p.m_mass;
        mean.y += (p.m_position.y - p.m_oldPosition.y) * p.m_mass;
        mean.z += (p.m_position.z - p.m_oldPosition.z) * p.m_mass;
        mass += p.m_mass;
    }
    if (mass <= 0.0f)
        return;
    mean.x /= mass;
    mean.y /= mass;
    mean.z /= mass;

    const float k = 1.0f - expf(-rate * step);
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        if (m_isClient && p.m_netControlled)
            continue;
        const float dx = (p.m_position.x - p.m_oldPosition.x - mean.x) * k;
        const float dy = (p.m_position.y - p.m_oldPosition.y - mean.y) * k;
        const float dz = (p.m_position.z - p.m_oldPosition.z - mean.z) * k;
        p.m_oldPosition.x += dx;
        p.m_oldPosition.y += dy;
        p.m_oldPosition.z += dz;
        p.m_lastMove.x -= dx;
        p.m_lastMove.y -= dy;
        p.m_lastMove.z -= dz;
    }
}

namespace {
// Axes of a joint's parent, from two directions: first along a, second the part of b across it.
struct JointFrame
{
    Vec3 x, y, z;
    bool set(const Vec3& a, const Vec3& b)
    {
        const float la = vecLength(a);
        if (la <= 1e-4f)
            return false;
        x = vecScale(a, 1.0f / la);
        const Vec3 across = vecSub(b, vecScale(x, vecDot(b, x)));
        const float lb = vecLength(across);
        if (lb <= 0.2f * vecLength(b) || lb <= 1e-4f)
            return false;
        y = vecScale(across, 1.0f / lb);
        z = vecCross(x, y);
        return true;
    }
    Vec3 local(const Vec3& v) const
    {
        Vec3 r;
        setVec(r, vecDot(v, x), vecDot(v, y), vecDot(v, z));
        return r;
    }
    Vec3 world(const Vec3& v) const
    {
        return vecAdd(vecAdd(vecScale(x, v.x), vecScale(y, v.y)), vecScale(z, v.z));
    }
};
} // namespace

// [CHOSEN, not recovered] SW_LEG_FRICTION. The particles have no joints, so a leg swings freely until
// a limit stops it. The thigh is measured in the trunk's axes and the shin in the thigh's, now and one
// step ago; a share of the difference is taken out of the stored speed. A turn or fall of the whole
// body changes neither and is not damped.
void RagDoll::applyLegFriction(float step)
{
    const float rate = ragdoll_settings::tuning().legFriction;
    if (rate <= 0.0f || !anatomyActive(ragdoll_settings::SW_LEG_FRICTION))
        return;
    const float k = 1.0f - expf(-rate * step);

    const Particle& h1 = m_particles[m_template->findParticleIndex(1)];
    const Particle& h6 = m_particles[m_template->findParticleIndex(6)];
    const Particle& s15 = m_particles[m_template->findParticleIndex(15)];
    const Particle& s31 = m_particles[m_template->findParticleIndex(31)];
    const Vec3 rightNow = vecSub(h1.m_position, h6.m_position);
    const Vec3 rightOld = vecSub(h1.m_oldPosition, h6.m_oldPosition);
    const Vec3 upNow = vecSub(vecAdd(s15.m_position, s31.m_position), vecAdd(h1.m_position, h6.m_position));
    const Vec3 upOld = vecSub(vecAdd(s15.m_oldPosition, s31.m_oldPosition),
                              vecAdd(h1.m_oldPosition, h6.m_oldPosition));
    JointFrame trunkNow, trunkOld;
    if (!trunkNow.set(rightNow, upNow) || !trunkOld.set(rightOld, upOld))
        return;

    static const int legs[2][3] = { { 1, 2, 4 }, { 6, 7, 9 } };
    for (int side = 0; side < 2; ++side)
    {
        const Particle& hip = m_particles[m_template->findParticleIndex(legs[side][0])];
        Particle& knee = m_particles[m_template->findParticleIndex(legs[side][1])];
        Particle& ankle = m_particles[m_template->findParticleIndex(legs[side][2])];
        if (m_isClient && (knee.m_netControlled || ankle.m_netControlled))
            continue;

        // Hip: the knee and the ankle below it move together.
        Vec3 now = trunkNow.local(vecSub(knee.m_position, hip.m_position));
        Vec3 old = trunkOld.local(vecSub(knee.m_oldPosition, hip.m_oldPosition));
        Vec3 wanted = vecAdd(old, vecScale(vecSub(now, old), k));
        const Vec3 kneeChange = vecSub(vecAdd(hip.m_oldPosition, trunkOld.world(wanted)), knee.m_oldPosition);
        knee.m_oldPosition = vecAdd(knee.m_oldPosition, kneeChange);
        knee.m_lastMove = vecSub(knee.m_lastMove, kneeChange);
        ankle.m_oldPosition = vecAdd(ankle.m_oldPosition, kneeChange);
        ankle.m_lastMove = vecSub(ankle.m_lastMove, kneeChange);

        JointFrame thighNow, thighOld;
        if (!thighNow.set(vecSub(knee.m_position, hip.m_position), rightNow)
            || !thighOld.set(vecSub(knee.m_oldPosition, hip.m_oldPosition), rightOld))
            continue;
        now = thighNow.local(vecSub(ankle.m_position, knee.m_position));
        old = thighOld.local(vecSub(ankle.m_oldPosition, knee.m_oldPosition));
        wanted = vecAdd(old, vecScale(vecSub(now, old), k));
        const Vec3 ankleChange = vecSub(vecAdd(knee.m_oldPosition, thighOld.world(wanted)), ankle.m_oldPosition);
        ankle.m_oldPosition = vecAdd(ankle.m_oldPosition, ankleChange);
        ankle.m_lastMove = vecSub(ankle.m_lastMove, ankleChange);
    }
}

// [TEMP] [RETIRE-WHEN: ragdoll-step1-verified] Every 0.1 s of the first 3 s: the mean speed and the
// speed of the head, knees, feet, elbows and hands relative to it (RMS and peak), in m/s.
void RagDoll::tempLogMotion(float step)
{
    m_tempLogAge += step;
    if (m_tempLogAge < m_tempLogNext || m_tempLogAge > 3.0f || !hfe::tempragdoll::enabled()
        || !hfe::tempragdoll::motionWanted())
        return;
    m_tempLogNext = m_tempLogAge + 0.1f;

    Vec3 mean;
    setVec(mean, 0.0f, 0.0f, 0.0f);
    float mass = 0.0f;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const Particle& p = m_particles[i];
        mean.x += (p.m_position.x - p.m_oldPosition.x) * p.m_mass;
        mean.y += (p.m_position.y - p.m_oldPosition.y) * p.m_mass;
        mean.z += (p.m_position.z - p.m_oldPosition.z) * p.m_mass;
        mass += p.m_mass;
    }
    if (mass <= 0.0f || step <= 0.0f)
        return;
    mean.x /= mass;
    mean.y /= mass;
    mean.z /= mass;

    float sum = 0.0f;
    float peak = 0.0f;
    int peakBone = -1;
    int count = 0;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const Particle& p = m_particles[i];
        const int b = p.m_bone;
        if (b == 1 || b == 6 || b == 15 || b == 31)
            continue;
        const float dx = (p.m_position.x - p.m_oldPosition.x - mean.x) / step;
        const float dy = (p.m_position.y - p.m_oldPosition.y - mean.y) / step;
        const float dz = (p.m_position.z - p.m_oldPosition.z - mean.z) / step;
        const float v2 = dx * dx + dy * dy + dz * dz;
        sum += v2;
        ++count;
        if (v2 > peak)
        {
            peak = v2;
            peakBone = b;
        }
    }
    const Vec3& centre = getCenter().m_position;
    hfe::tempragdoll::line("motion rd=%p client=%d t=%.2f mode=%d mean=%.2f limbRms=%.2f peak=%.2f bone=%d hip=%.2f,%.2f,%.2f",
                           static_cast<void*>(this), m_isClient ? 1 : 0, m_tempLogAge, m_updateMode,
                           sqrtf(mean.x * mean.x + mean.y * mean.y + mean.z * mean.z) / step,
                           count ? sqrtf(sum / static_cast<float>(count)) : 0.0f, sqrtf(peak), peakBone,
                           centre.x, centre.y, centre.z);
}

// Returns a function-local static (guarded in the ELF) - one shared slot.
const Vec3& RagDoll::getParticleSpeed(int bone)
{
    if (bone < 0)
        return Vec3::getZero();
    const int index = m_template->findParticleIndex(bone);
    if (index < 0)
        return Vec3::getZero();

    static Vec3 s_speed;
    const Particle& p = m_particles[index];
    s_speed.x = p.m_position.x - p.m_oldPosition.x;
    s_speed.y = p.m_position.y - p.m_oldPosition.y;
    s_speed.z = p.m_position.z - p.m_oldPosition.z;
    return s_speed;
}

// Hands the pending collision out once (clears the flag and restarts the debounce).
const RagDoll::ParticleCollision* RagDoll::getParticleCollision()
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08341DAB..08341DB0: JB also refuses an unordered criterion.
    if (!bf2x87::greaterEqual(bf2x87::wide(m_template->m_particleCollisionCriteria1),bf2x87::wide(0)))
#else
    if (m_template->m_particleCollisionCriteria1 < 0.0f)
#endif
        return 0;
    if (!m_hasCollision)
        return 0;
    m_hasCollision = false;
    m_collisionTimer = 0.0f;
    return &m_particleCollision;
}


// Integrates particles with the averaged Verlet displacement; client-controlled particles interpolate network positions.
// Clears acceleration and accumulated force afterward.

void RagDoll::verlet(float dt)
{
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        if (m_isClient && p.m_netControlled)
        {
            const Vec3 cur = p.m_position;
            float k = *rd_netInterpolate;
            // [CHOSEN, not recovered] A per-step blend toward the network position, tuned at
            // ragdoll_dT steps: off retail 1 - (1 - k)^(step ratio), the same pull per second.
            if (!hfe::tickrate::isRetailRate())
                k = 1.0f - powf(1.0f - k, ragdollStepRatio());
#if DEDICATED && !defined(_MSC_VER)
            p.m_position.x=simulation_arithmetic::interpolate(cur.x,p.m_netPosition.x,k,true);
            p.m_position.y=simulation_arithmetic::interpolate(cur.y,p.m_netPosition.y,k,false);
            p.m_position.z=simulation_arithmetic::interpolate(cur.z,p.m_netPosition.z,k,false);
#else
            p.m_position.x = (p.m_netPosition.x - cur.x) * k + cur.x;
            p.m_position.y = (p.m_netPosition.y - cur.y) * k + cur.y;
            p.m_position.z = (p.m_netPosition.z - cur.z) * k + cur.z;
#endif
            p.m_oldPosition = cur;
        }
        else
        {
            const Vec3 cur = p.m_position;
            Vec3 d;
#if DEDICATED && !defined(_MSC_VER)
            p.m_position.x=simulation_arithmetic::integrate(cur.x,p.m_oldPosition.x,p.m_acceleration.x,dt,p.m_lastMove.x,d.x,true);
            p.m_position.y=simulation_arithmetic::integrate(cur.y,p.m_oldPosition.y,p.m_acceleration.y,dt,p.m_lastMove.y,d.y,false);
            p.m_position.z=simulation_arithmetic::integrate(cur.z,p.m_oldPosition.z,p.m_acceleration.z,dt,p.m_lastMove.z,d.z,false);
#else
            d.x = cur.x - p.m_oldPosition.x + p.m_acceleration.x * dt * dt;
            d.y = cur.y - p.m_oldPosition.y + p.m_acceleration.y * dt * dt;
            d.z = cur.z - p.m_oldPosition.z + p.m_acceleration.z * dt * dt;
            p.m_position.x = cur.x + (d.x + p.m_lastMove.x) * 0.5f;
            p.m_position.y = cur.y + (d.y + p.m_lastMove.y) * 0.5f;
            p.m_position.z = cur.z + (d.z + p.m_lastMove.z) * 0.5f;
#endif
            p.m_oldPosition = cur;
            p.m_lastMove = d;
        }
        setVec(p.m_acceleration, 0.0f, 0.0f, 0.0f);
        setVec(p.m_force, 0.0f, 0.0f, 0.0f);
    }
}

// A hung body keeps the ragdoll's own gravity: the parachute code is tuned with it.
bool RagDoll::useWorldGravity() const
{
    return ragdoll_settings::enabled(ragdoll_settings::SW_WORLD_GRAVITY) && !hasPins();
}

// acc += force / mass, plus gravity ramped by m_gravityTime / m_gravityOverTime
// (a full 1.0 when the ramp length is not positive).
void RagDoll::accumulateForces()
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const Real fraction=greater(wide(m_gravityOverTime),wide(0))
        ? div(wide(m_gravityTime),wide(m_gravityOverTime)) : wide(1);
    for (auto& p : m_particles)
        p.m_acceleration=simulation_arithmetic::acceleration(p.m_acceleration,p.m_force,p.m_mass,
            mul(wide(m_template->m_gravity),fraction));
#else
    // [CHOSEN, not recovered] SW_WORLD_GRAVITY.
    const float gravity = useWorldGravity() ? -ragdoll_settings::tuning().worldGravity
                                            : m_template->m_gravity;
    float gravityFraction = 1.0f;
    if (m_gravityOverTime > 0.0f)
        gravityFraction = m_gravityTime / m_gravityOverTime;

    // [CHOSEN, not recovered] A force acts for the one step it is added in, so its velocity change is
    // force / mass x step. Off retail it is divided by the step ratio, so a hit pushes as hard as
    // with ragdoll_dT steps. Gravity is a lasting acceleration and stays as it is.
    float forceScale = 1.0f;
    if (!hfe::tickrate::isRetailRate())
        forceScale = 1.0f / ragdollStepRatio();
    bool tempForced = false;                        // [TEMP]
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        tempForced = tempForced || p.m_force.x != 0.0f || p.m_force.y != 0.0f || p.m_force.z != 0.0f;   // [TEMP]
        const float invMass = 1.0f / p.m_mass * forceScale;
        p.m_acceleration.x += p.m_force.x * invMass;
        p.m_acceleration.y += p.m_force.y * invMass;
        p.m_acceleration.z += p.m_force.z * invMass;
        p.m_acceleration.y += gravity * gravityFraction;
    }
    if (tempForced)                                 // [TEMP]
        ++m_tempCorpse.forceSteps;
#endif
}

// The impact strength is the particle's last displacement projected against the
// surface normal. It is recorded only past the template's two criteria (debounce time, minimum
// strength), and only if stronger than what is already pending.
void RagDoll::addHitImpact(Particle& particle, const Vec3& normal, int material)
{
    const RagDollTemplate* const t = m_template;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083421DD..08342238: the Y/X sum, Z addition and negation stay live
    // through both strength comparisons; only the accepted impact spills.
    using namespace bf2x87;
    const Real impact=-constraint_arithmetic::dot(normal,particle.m_lastMove);
    if (greaterEqual(wide(m_collisionTimer),wide(t->m_particleCollisionCriteria2)) &&
        greaterEqual(impact,wide(t->m_particleCollisionCriteria1))) {
        if (!m_hasCollision) { m_hasCollision=true; m_particleCollision.m_strength=0.0f; }
        if (greater(impact,wide(m_particleCollision.m_strength))) {
            m_particleCollision.m_strength=store(impact);
            m_particleCollision.m_material=material;
        }
    }
#else
    float impact = -(normal.z * particle.m_lastMove.z
                         + normal.y * particle.m_lastMove.y
                         + normal.x * particle.m_lastMove.x);
    // [CHOSEN, not recovered] lastMove is one step's displacement; off retail it is read as the
    // displacement of a ragdoll_dT step, so the criteria and sound strength keep their tuning.
    if (!hfe::tickrate::isRetailRate())
        impact /= ragdollStepRatio();
    if (m_collisionTimer >= t->m_particleCollisionCriteria2 && impact >= t->m_particleCollisionCriteria1)
    {
        if (!m_hasCollision)
        {
            m_hasCollision = true;
            m_particleCollision.m_strength = 0.0f;
        }
        if (impact > m_particleCollision.m_strength)
        {
            m_particleCollision.m_strength = impact;
            m_particleCollision.m_material = material;
        }
    }
#endif
}


// Separates intersecting thigh capsules by a quarter of the penetration per leg.

void RagDoll::checkCapsuleConstraints()
{
    RagDollTemplate* const t = m_template;
    Particle& a = m_particles[t->findParticleIndex(2)];
    Particle& b = m_particles[t->findParticleIndex(4)];
    Particle& c = m_particles[t->findParticleIndex(7)];
    Particle& d = m_particles[t->findParticleIndex(9)];

    Vec3 contact;
    setVec(contact, 0.0f, 0.0f, 0.0f);
    Vec3 normal;
    setVec(normal, 0.0f, 0.0f, 0.0f);
    float depth = 0.0f;

    if (hfe::world::capsuleVsCapsuleCollision(a.m_position, b.m_position, c.m_position, d.m_position,
                                              *rd_boneSize, contact, normal, depth))
    {
#if DEDICATED && !defined(_MSC_VER)
        constraint_arithmetic::capsuleMove(a.m_position,b.m_position,c.m_position,d.m_position,normal,depth);
#else
        const float penetration = -depth;
        const float px = normal.x * 0.5f * penetration * 0.5f;
        const float py = normal.y * 0.5f * penetration * 0.5f;
        const float pz = 0.5f * (penetration * (normal.z * 0.5f));
        a.m_position.x += px; a.m_position.y += py; a.m_position.z += pz;
        b.m_position.x += px; b.m_position.y += py; b.m_position.z += pz;
        c.m_position.x -= px; c.m_position.y -= py; c.m_position.z -= pz;
        d.m_position.x -= px; d.m_position.y -= py; d.m_position.z -= pz;
#endif
    }
}


// Collects nearby collision-LOD-2 objects around the hip; rejected bounds leave null entries.
// Requires hip bone 6. Sphere conversion uses the inverse rotation only.

void RagDoll::getCollidingObjects()
{
    typedef hfe::world::object_detail::LayoutAccess L;

    m_objects.clear();

    const int centreIndex = m_template->findParticleIndex(6);
    if (centreIndex == -1)
        std::abort();
    const Vec3& centre = m_particles[centreIndex].m_position;

    RagDollObjectPredicator predicator(0x100u);
    hfe::world::objectManager->getObjectsFromGrid(centre, *rd_completeCollRadius, m_objects, &predicator);

    for (size_t i = 0; i < m_objects.size(); ++i)
    {
        hfe::world::IObject* const object = m_objects[i];
        if (!object->hasCollisionLod(2))
        {
            m_objects[i] = 0;
            continue;
        }
        hfe::world::ICollisionMesh* const mesh =
            static_cast<hfe::world::ICollisionMesh*>(L::collisionMesh(object));       // +0x40
        const hfe::LocalBoundingBox* const box =
            static_cast<const hfe::LocalBoundingBox*>(mesh->getBoundingBox(2));
        const Mat4& abs = object->getAbsoluteTransformation();
        const Mat4& inv = object->getInvAbsoluteTransformation();
#if DEDICATED && !defined(_MSC_VER)
        // ELF 083425AF..0834263D: the relative coordinates and all dot sums stay live.
        using namespace hfe::world::response_arithmetic;
        const Vector delta = difference(centre,*reinterpret_cast<const Vec3*>(&abs.m[12]));
        stored(delta);
        Vec3 local;
        for (int lane=0;lane<3;++lane)
            (&local.x)[lane]=store(add(add(mul(wide(inv.m[4+lane]),delta.y),
                mul(wide(inv.m[lane]),delta.x)),mul(wide(inv.m[8+lane]),delta.z)));
#else
        const float dy = centre.y - abs.m[13];
        const float dx = centre.x - abs.m[12];
        const float dz = centre.z - abs.m[14];
        Vec3 local;
        local.x = inv.m[4] * dy + inv.m[0] * dx + inv.m[8] * dz;
        local.y = inv.m[5] * dy + inv.m[1] * dx + inv.m[9] * dz;
        local.z = dy * inv.m[6] + dx * inv.m[2] + dz * inv.m[10];
#endif
        if (!box->intersectSphere(local, *rd_completeCollRadius))
            m_objects[i] = 0;
    }

    // [CHOSEN, not recovered] A body hanging from an object does not collide with that object; a crew
    // body does not collide with its own vehicle at first (SW_SEAT_EXIT, ignoreObjectFor).
    hfe::world::IObject* const ignored = m_ignoreTime > 0.0f ? m_ignoreObject.get() : 0;
    for (size_t i = 0; i < m_objects.size(); ++i)
    {
        if (!m_objects[i])
            continue;
        if (ignored && hfe::world::getRootParent(m_objects[i]) == ignored)
        {
            m_objects[i] = 0;
            ++m_tempCorpse.seatSkips;                       // [TEMP]
            m_tempCorpse.seatSkipLastAt = m_tempLogAge;      // [TEMP]
            continue;
        }
        for (size_t k = 0; k < m_pins.size(); ++k)
        {
            hfe::world::IObject* const anchor = m_pins[k].m_anchor.get();
            if (anchor && hfe::world::getRootParent(m_objects[i]) == hfe::world::getRootParent(anchor))
            {
                m_objects[i] = 0;
                break;
            }
        }
    }
}

void RagDoll::ignoreObjectFor(hfe::world::IObject* object, float seconds)
{
    if (!object || seconds <= 0.0f)
        return;
    m_ignoreObject = hfe::world::getRootParent(object)->getWeakPtr();
    m_ignoreTime = seconds;
}

// [CHOSEN, not recovered] A body can be made below the surface (seen on a client's own corpse), and
// the first collision step then throws it up at tens of m/s. Terrain is checked from 2 m above each
// particle. Objects are only checked from just above the highest particle, so that a ceiling over a
// standing soldier is not taken for a floor.
float RagDoll::depthUnderSurface()
{
    typedef hfe::world::object_detail::LayoutAccess L;

    const float kClear = 0.15f;       // a particle this far under a surface starts inside it
    if (m_particles.empty())
        return 0.0f;

    float highest = m_particles[0].m_position.y;
    for (size_t i = 1; i < m_particles.size(); ++i)
        if (m_particles[i].m_position.y > highest)
            highest = m_particles[i].m_position.y;

    float lift = 0.0f;
    hfe::world::IHeightmapCluster* const cluster =
        reinterpret_cast<hfe::world::IHeightmapCluster*>(hfe::world::heightmapCluster);
    getCollidingObjects();
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const Particle& p = m_particles[i];
        const Vec3 at = p.m_position;
        if (cluster)
        {
            Vec3 above = at;
            above.y += 2.0f;
            Vec3 hitPoint, normal;
            float fraction = 0.0f;
            unsigned char material = 0;
            if (cluster->intersectRayInWorldCoords(above, at, hitPoint, fraction, normal, material, true)
                && material != 1 && normal.y > 0.0f && hitPoint.y - at.y > kClear
                && hitPoint.y + p.m_size - at.y > lift)
                lift = hitPoint.y + p.m_size - at.y;
        }
        Vec3 start = at;
        start.y = highest + 0.3f;
        Vec3 sweep;
        sweep.x = 0.0f;
        sweep.y = at.y - start.y;
        sweep.z = 0.0f;
        for (size_t o = 0; o < m_objects.size(); ++o)
        {
            hfe::world::IObject* const object = m_objects[o];
            if (!object || !object->hasCollisionLod(2))
                continue;
            hfe::world::IPhysicsNode* const node =
                static_cast<hfe::world::IPhysicsNode*>(L::physicsNode(object));
            if (node && node->getIsMobile())      // a vehicle over the legs is not a floor
                continue;
            hfe::world::ICollisionMesh* const mesh =
                static_cast<hfe::world::ICollisionMesh*>(L::collisionMesh(object));
            Vec3 normal, point;
            float planeDist = 0.0f;
            float along = 0.0f;
            int material = 0;
            if (!mesh->getDistance(2, false, object->getAbsoluteTransformation(),
                                   object->getInvAbsoluteTransformation(), start, sweep, normal, point,
                                   planeDist, along, &material, 0, true, true))
                continue;
            if (normal.y < 0.7f)      // only floors
                continue;
            const float surface = point.y;
            if (surface - at.y > kClear && surface <= start.y && surface + p.m_size - at.y > lift)
                lift = surface + p.m_size - at.y;
        }
    }
    restoreCollidingObjects();
    return lift;
}

void RagDoll::liftBy(float height)
{
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        m_particles[i].m_position.y += height;
        m_particles[i].m_oldPosition.y += height;
    }
    m_tempCorpse.start[1] += height;                // [TEMP] measure from the lifted body
    m_tempCorpse.stepLast[1] += height;             // [TEMP]
    for (size_t i = 0; i < m_tempLast.size(); ++i)   // [TEMP]
        m_tempLast[i].y += height;
}

// static: empties the shared list.
void RagDoll::restoreCollidingObjects()
{
    m_objects.clear();
}


// Pushes both capsule ends out of intersecting LOD-2 meshes and updates history to avoid adding velocity.
// Reuses three shared scratch vectors; not reentrant.

void RagDoll::checkCollisionCapsulesAgainstObjects()
{
    typedef hfe::world::object_detail::LayoutAccess L;

    if (!*rd_useCapsuleCollision)
        return;

    static std::vector<Vec3>  intersectNormal;
    static std::vector<Vec3>  intersectionPoint;
    static std::vector<float> vecPassedByProjectedOnNormal;
    intersectNormal.clear();
    intersectionPoint.clear();
    vecPassedByProjectedOnNormal.clear();

    for (size_t o = 0; o < m_objects.size(); ++o)
    {
        hfe::world::IObject* const object = m_objects[o];
        if (!object)
            continue;
        if (!object->hasCollisionLod(2))
            continue;
        hfe::world::ICollisionMesh* const mesh =
            static_cast<hfe::world::ICollisionMesh*>(L::collisionMesh(object));

        std::list<RagDollTemplate::Constraint>& capsules = m_template->m_capsuleConstraints;
        for (std::list<RagDollTemplate::Constraint>::iterator it = capsules.begin(); it != capsules.end(); ++it)
        {
            Particle& a = m_particles[it->m_a];
            Particle& b = m_particles[it->m_b];
            Vec3 axis;
            axis.x = b.m_position.x - a.m_position.x;
            axis.y = b.m_position.y - a.m_position.y;
            axis.z = b.m_position.z - a.m_position.z;

            intersectNormal.clear();
            intersectionPoint.clear();
            vecPassedByProjectedOnNormal.clear();

            const Mat4& inv = object->getInvAbsoluteTransformation();
            const Mat4& abs = object->getAbsoluteTransformation();
            mesh->getDistanceToCapsules(2, abs, inv, a.m_position, axis, a.m_size,
                                        intersectNormal, intersectionPoint, vecPassedByProjectedOnNormal);

            for (size_t k = 0; k < intersectNormal.size(); ++k)
            {
                const float depth = vecPassedByProjectedOnNormal[k];
#if DEDICATED && !defined(_MSC_VER)
                // ELF 08342ABF: JB includes unordered depth; the first X update
                // consumes the live product, while B reloads its float copy.
                if (!bf2x87::greaterEqual(bf2x87::wide(depth),bf2x87::wide(0))) {
                    const Vec3& normal=intersectNormal[k];
                    using namespace bf2x87;
                    const Real penetration=-wide(depth);
                    const Real x=mul(penetration,wide(normal.x));
                    const Vec3 correction{store(x),store(mul(penetration,wide(normal.y))),store(mul(penetration,wide(normal.z)))};
                    a.m_position={store(add(x,wide(a.m_position.x))),store(add(wide(correction.y),wide(a.m_position.y))),store(add(wide(correction.z),wide(a.m_position.z)))};
                    a.m_oldPosition=a.m_position;
                    constraint_arithmetic::addStored(b.m_position,correction,false);
                    b.m_oldPosition=b.m_position;
                }
#else
                if (depth < 0.0f)
                {
                    const Vec3& n = intersectNormal[k];
                    a.m_position.x += n.x * -depth;
                    a.m_position.y += n.y * -depth;
                    a.m_position.z += n.z * -depth;
                    a.m_oldPosition = a.m_position;
                    b.m_position.x += n.x * -depth;
                    b.m_position.y += n.y * -depth;
                    b.m_position.z += n.z * -depth;
                    b.m_oldPosition = b.m_position;
                }
#endif
            }
        }
    }
}


// Constrains particle motion against world geometry using swept collision queries.

void RagDoll::checkCollisionConstraints()
{
    typedef hfe::world::object_detail::LayoutAccess L;

    if (m_updateMode <= 1)
        checkCapsuleConstraints();

    if (*rd_useObjectCollision)
    {
        for (size_t i = 0; i < m_particles.size(); ++i)
        {
            Particle& p = m_particles[i];
            p.m_collided = false;
            if (m_updateMode > 1)
            {
                const int b = p.m_bone;
                if (b == 2 || b == 7 || b == 16 || b == 32 || b == 47)
                    continue;
            }
            if (m_isClient && p.m_netControlled)
                continue;

            const float radius = p.m_size;
            for (size_t o = 0; o < m_objects.size(); ++o)
            {
                hfe::world::IObject* const object = m_objects[o];
                if (!object)
                    continue;
                if (object->hasCollisionLod(2) != true)
                    continue;
                hfe::world::ICollisionMesh* const mesh =
                    static_cast<hfe::world::ICollisionMesh*>(L::collisionMesh(object));

#if DEDICATED && !defined(_MSC_VER)
                const constraint_arithmetic::Motion motion=constraint_arithmetic::motion(p.m_oldPosition,p.m_position,radius,false);
                const Vec3& start=motion.start;
                const Vec3& n=motion.normal;
                const Vec3& sweep=motion.sweep;
                const Vec3& rayEnd=motion.end;
#else
                Vec3 start = p.m_oldPosition;
                const Vec3 end = p.m_position;
                Vec3 dir;
                dir.x = end.x - start.x;
                dir.y = end.y - start.y;
                dir.z = end.z - start.z;
                if (dir.x * dir.x + dir.y * dir.y + dir.z * dir.z <= FLT_EPSILON)
                {
                    start.x = end.x;
                    start.y = radius * 0.5f + end.y;
                    start.z = end.z;
                    dir.x = end.x - start.x;
                    dir.y = end.y - start.y;
                    dir.z = end.z - start.z;
                }
                Vec3 n = dir;
                normalizeShipped(n);
                Vec3 sweep;                              // the motion, extended by one radius
                sweep.x = dir.x + radius * n.x;
                sweep.y = dir.y + radius * n.y;
                sweep.z = dir.z + radius * n.z;
                Vec3 rayEnd;
                rayEnd.x = end.x + radius * n.x;
                rayEnd.y = radius * n.y + end.y;
                rayEnd.z = end.z + radius * n.z;
#endif

                Vec3 normal;
                Vec3 point;
                float planeDist = 0.0f;
                float along = 0.0f;
                int material = 0;
#if DEDICATED && !defined(_MSC_VER)
                const Mat4& inv=object->getInvAbsoluteTransformation();
                const Mat4& abs=object->getAbsoluteTransformation();
#else
                const Mat4& abs = object->getAbsoluteTransformation();
                const Mat4& inv = object->getInvAbsoluteTransformation();
#endif
                const bool hit = mesh->getDistance(2, false, abs, inv, start, sweep, normal, point,
                                                   planeDist, along, &material, 0, true, true);
#if DEDICATED && !defined(_MSC_VER)
                if (hit && bf2x87::greater(bf2x87::wide(0),constraint_arithmetic::dot(normal,n)))
#else
                if (hit && 0.0f > normal.y * n.y + normal.x * n.x + normal.z * n.z)
#endif
                {
                    p.m_collided = true;
#if DEDICATED && !defined(_MSC_VER)
                    p.m_position=constraint_arithmetic::collisionPosition(rayEnd,normal,along,radius,n);
#else
                    Vec3 hitPos;
                    hitPos.x = rayEnd.x - normal.x * along;
                    hitPos.y = rayEnd.y - normal.y * along;
                    hitPos.z = rayEnd.z - normal.z * along;
                    p.m_position.x = hitPos.x - radius * n.x;
                    p.m_position.y = hitPos.y - radius * n.y;
                    p.m_position.z = hitPos.z - radius * n.z;
#endif
                    p.m_oldPosition = p.m_position;
                    m_settled = true;
                    addHitImpact(p, normal, material);
                    applyContact(p, normal);                        // [CHOSEN, not recovered]
                    break;                                          // next particle
                }
                if (!m_awake)
                    wakeUp();
            }
        }
    }

    if (*rd_useLandCollision)
    {
        hfe::world::IHeightmapCluster* const cluster =
            reinterpret_cast<hfe::world::IHeightmapCluster*>(hfe::world::heightmapCluster);
        for (size_t i = 0; i < m_particles.size(); ++i)
        {
            Particle& p = m_particles[i];
            if (p.m_collided)
            {
                p.m_collided = false;
                continue;
            }
            if (m_isClient && p.m_netControlled)
                continue;

            const float radius = p.m_size;
#if DEDICATED && !defined(_MSC_VER)
            const constraint_arithmetic::Motion motion=constraint_arithmetic::motion(p.m_oldPosition,p.m_position,radius,true);
            const Vec3& start=motion.start;
            const Vec3& n=motion.normal;
            const Vec3& rayEnd=motion.end;
#else
            Vec3 start = p.m_oldPosition;
            const Vec3 end = p.m_position;
            Vec3 dir;
            dir.x = end.x - start.x;
            dir.y = end.y - start.y;
            dir.z = end.z - start.z;
            if (dir.x * dir.x + dir.y * dir.y + dir.z * dir.z <= FLT_EPSILON)
            {
                start.x = end.x;
                start.y = radius * 0.5f + end.y;
                start.z = end.z;
                dir.x = end.x - start.x;
                dir.y = end.y - start.y;
                dir.z = end.z - start.z;
            }
            Vec3 n = dir;
            normalizeShipped(n);
            Vec3 rayEnd;
            rayEnd.x = end.x + radius * n.x;
            rayEnd.y = radius * n.y + end.y;
            rayEnd.z = end.z + radius * n.z;
#endif

            Vec3 hitPoint;
            float fraction = 0.0f;
            Vec3 normal;
            unsigned char material = 0;
            const bool hit = cluster->intersectRayInWorldCoords(start, rayEnd, hitPoint, fraction,
                                                                normal, material, true);
            if (hit && material != 1)
            {
#if DEDICATED && !defined(_MSC_VER)
                if (bf2x87::greater(bf2x87::wide(0),constraint_arithmetic::dot(n,normal)))
#else
                if (0.0f > n.y * normal.y + n.x * normal.x + n.z * normal.z)
#endif
                {
#if DEDICATED && !defined(_MSC_VER)
                    p.m_position=constraint_arithmetic::collisionPosition(rayEnd,normal,fraction,radius,n);
#else
                    Vec3 hitPos;
                    hitPos.x = rayEnd.x - normal.x * fraction;
                    hitPos.y = rayEnd.y - normal.y * fraction;
                    hitPos.z = rayEnd.z - normal.z * fraction;
                    p.m_position.x = hitPos.x - radius * n.x;
                    p.m_position.y = hitPos.y - radius * n.y;
                    p.m_position.z = hitPos.z - radius * n.z;
                    // [CHOSEN, not recovered] Static ground friction (ragDoll.openbf2GroundFriction, 0 = off).
                    // The retail contact stops all speed but keeps the sideways part of the step, so a body
                    // creeps down every slope (g * dt * sin of the angle). Coulomb: the contact may remove
                    // the sideways step up to mu times the depth it was pushed out by (the normal part).
                    // A slope with tan(angle) <= mu holds the part still; a steeper one creeps slower.
                    const float mu = ragdoll_settings::tuning().groundFriction;
                    if (mu > 0.0f)
                    {
                        const float stepNormal = (end.x - start.x) * normal.x + (end.y - start.y) * normal.y
                                                 + (end.z - start.z) * normal.z;
                        Vec3 tangent;
                        tangent.x = (end.x - start.x) - normal.x * stepNormal;
                        tangent.y = (end.y - start.y) - normal.y * stepNormal;
                        tangent.z = (end.z - start.z) - normal.z * stepNormal;
                        const float tangentLength = sqrtf(tangent.x * tangent.x + tangent.y * tangent.y
                                                          + tangent.z * tangent.z);
                        if (tangentLength > 1e-9f)
                        {
                            const float remove = fminf(tangentLength, mu * fraction) / tangentLength;
                            p.m_position.x -= tangent.x * remove;
                            p.m_position.y -= tangent.y * remove;
                            p.m_position.z -= tangent.z * remove;
                        }
                    }
#endif
                    p.m_oldPosition = p.m_position;
                    m_settled = true;
                    addHitImpact(p, normal, material);
                    applyContact(p, normal);                        // [CHOSEN, not recovered]
                    continue;
                }
            }

            const float waterLevel = cluster->getWaterLevelInWorldCoords(p.m_position);
#if DEDICATED && !defined(_MSC_VER)
            if (!bf2x87::greater(bf2x87::wide(waterLevel),bf2x87::wide(p.m_position.y)))
#else
            if (waterLevel <= p.m_position.y)
#endif
                continue;
            // Under water: drift toward (x, waterLevel, z) by one percent, velocity zeroed.
#if DEDICATED && !defined(_MSC_VER)
            constraint_arithmetic::waterMove(p.m_position,waterLevel);
#else
            p.m_position.y += (waterLevel - p.m_position.y) * 0.01f;
#endif
            p.m_oldPosition = p.m_position;
        }
    }

    if (m_updateMode <= 1)
        checkCollisionCapsulesAgainstObjects();
}


// Applies mass-weighted distance constraints; client-controlled particles retain network positions.

void RagDoll::checkDistanceConstraints()
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace constraint_arithmetic;
    auto& constraints=m_template->m_distanceConstraints;
    for (auto it=constraints.begin();it!=constraints.end();++it) {
        Particle& a=m_particles[it->m_a];
        Particle& b=m_particles[it->m_b];
        if (m_isClient&&a.m_netControlled&&b.m_netControlled) continue;
        const Pair p=pair(a.m_position,b.m_position);
        // ELF 08343BD9..08343BDB: JB includes unordered.
        if (greaterEqual(wide(0.0001f),p.length)) continue;
        const Real inverseA=div(wide(1),wide(a.m_mass));
        const Real inverseB=div(wide(1),wide(b.m_mass));
        const Real f=factor(p.length,it->m_length,inverseA,inverseB);
        if (!(m_isClient&&a.m_netControlled)) move(a.m_position,p.delta,f,inverseA,false);
        if (!(m_isClient&&b.m_netControlled)) move(b.m_position,p.delta,f,inverseB,true);
    }
#else
    std::list<RagDollTemplate::Constraint>& constraints = m_template->m_distanceConstraints;
    for (std::list<RagDollTemplate::Constraint>::iterator it = constraints.begin(); it != constraints.end(); ++it)
    {
        Particle& a = m_particles[it->m_a];
        Particle& b = m_particles[it->m_b];
        if (m_isClient && a.m_netControlled && b.m_netControlled)
            continue;
        if (replacesDistance(it->m_a, it->m_b))              // [CHOSEN, not recovered] step 3: the neck
            continue;

        const float dx = b.m_position.x - a.m_position.x;
        const float dy = b.m_position.y - a.m_position.y;
        const float dz = b.m_position.z - a.m_position.z;
        const float len = sqrtf(dy * dy + dx * dx + dz * dz);
        if (len > 0.0001f)
        {
            const float invA = 1.0f / a.m_mass;
            const float invB = 1.0f / b.m_mass;
            // [CHOSEN, not recovered] a bent neck has its own head-to-hip lengths
            const float f = (len - constraintLength(it->m_a, it->m_b, it->m_length)) / (len * (invA + invB));
            if (!(m_isClient && a.m_netControlled))
            {
                a.m_position.x += dx * f * invA;
                a.m_position.y += dy * f * invA;
                a.m_position.z += dz * f * invA;
            }
            if (!(m_isClient && b.m_netControlled))
            {
                b.m_position.x -= dx * f * invB;
                b.m_position.y -= dy * f * invB;
                b.m_position.z -= dz * f * invB;
            }
        }
    }
#endif
}

// The same projection, applied only while the pair is closer than its limit -
// it keeps two particles apart (ragDollConstraints.inc calls them "no less than" constraints).
void RagDoll::checkDistanceLessThanConstraints()
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace constraint_arithmetic;
    auto& constraints=m_template->m_distanceLessThanConstraints;
    for (auto it=constraints.begin();it!=constraints.end();++it) {
        Particle& a=m_particles[it->m_a];
        Particle& b=m_particles[it->m_b];
        if (m_isClient&&a.m_netControlled&&b.m_netControlled) continue;
        const Pair p=pair(a.m_position,b.m_position);
        if (greaterEqual(wide(0.0001f),p.length)) continue;
        if (!greater(wide(it->m_minDistance),p.length)) continue;
        const Real inverseA=div(wide(1),wide(a.m_mass));
        const Real inverseB=div(wide(1),wide(b.m_mass));
        const Real f=factor(p.length,it->m_minDistance,inverseA,inverseB);
        if (!(m_isClient&&a.m_netControlled)) move(a.m_position,p.delta,f,inverseA,false);
        if (!(m_isClient&&b.m_netControlled)) move(b.m_position,p.delta,f,inverseB,true);
    }
#else
    std::list<RagDollTemplate::DistanceLessThanConstraint>& constraints = m_template->m_distanceLessThanConstraints;
    for (std::list<RagDollTemplate::DistanceLessThanConstraint>::iterator it = constraints.begin();
         it != constraints.end(); ++it)
    {
        Particle& a = m_particles[it->m_a];
        Particle& b = m_particles[it->m_b];
        if (m_isClient && a.m_netControlled && b.m_netControlled)
            continue;

        const float dx = b.m_position.x - a.m_position.x;
        const float dy = b.m_position.y - a.m_position.y;
        const float dz = b.m_position.z - a.m_position.z;
        const float len = sqrtf(dy * dy + dx * dx + dz * dz);
        if (len > 0.0001f && it->m_minDistance > len)
        {
            const float invA = 1.0f / a.m_mass;
            const float invB = 1.0f / b.m_mass;
            const float f = (len - it->m_minDistance) / (len * (invA + invB));
            if (!(m_isClient && a.m_netControlled))
            {
                a.m_position.x += dx * f * invA;
                a.m_position.y += dy * f * invA;
                a.m_position.z += dz * f * invA;
            }
            if (!(m_isClient && b.m_netControlled))
            {
                b.m_position.x -= dx * f * invB;
                b.m_position.y -= dy * f * invB;
                b.m_position.z -= dz * f * invB;
            }
        }
    }
#endif
}

// Constraint debug drawing: each segment is the renderer's debug cylinder (CID 81016) stretched
// between its two points, 0.002 thick, coloured through the mesh's IID 80007 interface.
namespace {

// The cylinder publishes an explicit geometry table, not a complete C++ interface.
// BF2.exe 0x7E744A calls +0xF8; ELF 0x8344368 / 0x8345E27 call +0xFC.
// Native static geometry tables retain PE order, selected by geometry_part::slot.
void setDebugCylinderColour(void* mesh, const hfe::Vec4& colour)
{
    typedef void (__thiscall* SetColour)(void*, const hfe::Vec4&);
    hfe::world::geometry_part::slot<SetColour>(mesh, 0xF8, 0xFC)(mesh, colour);
}

const unsigned int kDebugCylinderTemplate = 81016u; // BF2.exe ds:0x94F660; ELF ds:0x8983DD4
const unsigned int kIDebugCylinderMesh = 80007u;   // IID_IDebugCylinderMesh (BF2.exe ds:0x94F5D0)

hfe::geom::IDebugRenderer* debugRenderer()
{
    // BF2.exe 0x7E718E: ClassManager +0x48; ELF 0x8343F81 / 0x8345911: +0x4C.
    return static_cast<hfe::geom::IDebugRenderer*>(hfe::classManager->getSingleton(std::string("DebugRenderer")));
}

// The shared segment body (BF2.exe 0x7E71B0..0x7E7450, ELF 0x8343F40): scale(0.002, 0.002, |d|)
// times the orthonormal basis built from d, translated to the midpoint, queued and coloured. The
// renderer and the acquired geometry are used unchecked; only the colour interface is tested.
void queueSegment(hfe::geom::IDebugRenderer* renderer, const hfe::Vec3& from, const hfe::Vec3& to,
                  const hfe::Vec4& colour, bool constraint = false)
{
    hfe::Vec3 d;
    d.x = to.x - from.x;
    d.y = to.y - from.y;
    d.z = to.z - from.z;

    hfe::Mat4 transform = hfe::Mat4::getIdentity();
    hfe::Vec3 thickness;
    thickness.x = 0.002f;
    thickness.y = 0.002f;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08345A04..08345AE0: debug constraint length reloads the saved delta.
    if (constraint) {
        using namespace bf2x87;
        thickness.z=store(constraint_arithmetic::rootAcross(add(add(mul(wide(d.x),wide(d.x)),
            mul(wide(d.y),wide(d.y))),mul(wide(d.z),wide(d.z)))));
    } else
#endif
    thickness.z = std::sqrt(d.z * d.z + d.y * d.y + d.x * d.x);
    transform.scale(thickness);

    // Rows: x (1,0,0), y (0,1,0), z = d; y.makeOrthonormalBasis(z, x), as the call is made.
    hfe::Vec3 right; right.x = 1.0f; right.y = 0.0f; right.z = 0.0f;
    hfe::Vec3 up;    up.x    = 0.0f; up.y    = 1.0f; up.z    = 0.0f;
    hfe::Vec3 forward = d;
    up.makeOrthonormalBasis(forward, right);
    hfe::Mat4 basis = hfe::Mat4::getIdentity();
    basis.m[0]  = right.x;   basis.m[1]  = right.y;   basis.m[2]  = right.z;
    basis.m[4]  = up.x;      basis.m[5]  = up.y;      basis.m[6]  = up.z;
    basis.m[8]  = forward.x; basis.m[9]  = forward.y; basis.m[10] = forward.z;
#if DEDICATED && !defined(_MSC_VER)
    if (constraint) {
        using namespace bf2x87;
        // ELF 08345BE9..08345C41: midpoint products survive their FSTS copies.
        basis.m[12]=store(add(mul(wide(d.x),wide(0.5f)),wide(from.x)));
        basis.m[13]=store(add(mul(wide(d.y),wide(0.5f)),wide(from.y)));
        basis.m[14]=store(add(mul(wide(0.5f),wide(d.z)),wide(from.z)));
    } else {
#endif
    basis.m[12] = d.x * 0.5f + from.x;
    basis.m[13] = d.y * 0.5f + from.y;
    basis.m[14] = d.z * 0.5f + from.z;
#if DEDICATED && !defined(_MSC_VER)
    }
#endif

    const hfe::Mat4 scaled = transform;
    transform.mult(scaled, basis);

    // Both images: queue +0x14, acquire +0x18, queryInterface +0x0C; no ownership change.
    renderer->queueGeometry(kDebugCylinderTemplate, transform, std::string(""));
    hfe::IBase* geometry = static_cast<hfe::IBase*>(renderer->acquireGeometry(kDebugCylinderTemplate));
    void* mesh = geometry->queryInterface(kIDebugCylinderMesh);
    if (mesh)
        setDebugCylinderColour(mesh, colour);
}

} // namespace

// ELF 0x8343F40. No caller in the ELF, and BF2.exe has no copy (the linker dropped it); kept as the
// ELF has it.
void RagDoll::drawDebugLine(const Vec3& from, const Vec3& to, const hfe::Vec4& colour)
{
    queueSegment(debugRenderer(), from, to, colour);
}

// BF2.exe 0x7E7160 (ELF 0x83458D0): every distance constraint as a red segment between its two
// particles. The renderer is looked up once, before the loop.
void RagDoll::drawConstraints()
{
    hfe::geom::IDebugRenderer* renderer = debugRenderer();
    hfe::Vec4 red;
    red.x = 1.0f; red.y = 0.0f; red.z = 0.0f; red.w = 1.0f;
    for (std::list<RagDollTemplate::Constraint>::iterator it = m_template->m_distanceConstraints.begin();
         it != m_template->m_distanceConstraints.end(); ++it)
        queueSegment(renderer, m_particles[it->m_a].m_position, m_particles[it->m_b].m_position, red, true);
}


// Enforces angular constraints by projecting endpoint distance, then restoring adjacent segment lengths.
// Positive targets are minima with the shipped 9999 upper bound; negative targets are maxima.
// Original inverse-mass weighting is preserved.

void RagDoll::checkAngularConstraints()
{
    if (!*rd_useAngularConstraints || deathModelOn())     // [CHOSEN] the anatomical limits replace them
        return;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 083443B0..08344922: inverse masses and their sum remain independent
    // live values; the AB sqrtf fallback spills all three, the BC fallback only C.
    using namespace constraint_arithmetic;
    const Real epsilon=wide(0.0001f);
    for (auto& constraint : m_template->m_angularConstraints) {
        Particle& a=m_particles[constraint.m_a];
        Particle& c=m_particles[constraint.m_c];
        const Pair ac=pair(a.m_position,c.m_position,nullptr,nullptr,nullptr,true);
        if (greaterEqual(epsilon,ac.length)) continue;
        const float target=less(wide(constraint.m_distAC),wide(0)) ? -constraint.m_distAC : constraint.m_distAC;
        const Real low=less(wide(constraint.m_distAC),wide(0)) ? wide(0) : wide(target);
        const Real high=less(wide(constraint.m_distAC),wide(0)) ? wide(target) : wide(9999);
        if (!(greater(low,ac.length) || greater(ac.length,high))) continue;
        Real inverseA=div(wide(1),wide(a.m_mass));
        Real inverseC=div(wide(1),wide(c.m_mass));
        Real sum=add(inverseA,inverseC);
        const Real f=div(sub(ac.length,wide(target)),mul(sum,ac.length));
        if (!(m_isClient && a.m_netControlled)) move(a.m_position,ac.delta,f,inverseA,false);
        if (!(m_isClient && c.m_netControlled)) move(c.m_position,ac.delta,f,inverseC,true);

        Particle& b=m_particles[constraint.m_b];
        const Pair ab=pair(b.m_position,a.m_position,&inverseA,&inverseC,&sum);
        if (greaterEqual(epsilon,ab.length)) continue;
        const Real fab=div(sub(ab.length,wide(constraint.m_distAB)),mul(sum,ab.length));
        if (!(m_isClient && b.m_netControlled)) move(b.m_position,ab.delta,fab,inverseC,false);
        if (!(m_isClient && a.m_netControlled)) move(a.m_position,ab.delta,fab,inverseA,true);

        const Pair cb=pair(c.m_position,b.m_position,&inverseC);
        if (greaterEqual(epsilon,cb.length)) continue;
        const Real fcb=factor(cb.length,constraint.m_distBC,inverseC,inverseC);
        if (!(m_isClient && c.m_netControlled)) move(c.m_position,cb.delta,fcb,inverseC,false);
        if (!(m_isClient && b.m_netControlled)) move(b.m_position,cb.delta,fcb,inverseC,true);
    }
#else
    std::list<RagDollTemplate::AngleConstraint>& constraints = m_template->m_angularConstraints;
    for (std::list<RagDollTemplate::AngleConstraint>::iterator it = constraints.begin(); it != constraints.end(); ++it)
    {
        if (replacesAngle(it->m_a, it->m_b, it->m_c))    // [CHOSEN, not recovered] a step 2 limit does it
            continue;
        Particle& a = m_particles[it->m_a];
        Particle& c = m_particles[it->m_c];
        Particle& b = m_particles[it->m_b];

        const float dx = c.m_position.x - a.m_position.x;
        const float dy = c.m_position.y - a.m_position.y;
        const float dz = c.m_position.z - a.m_position.z;
        const float len = sqrtf(dz * dz + dy * dy + dx * dx);
        if (len <= 0.0001f)
            continue;

        float lo, hi, target;
        if (it->m_distAC >= 0.0f)
        {
            lo = it->m_distAC;
            target = lo;
            hi = 9999.0f;
        }
        else
        {
            lo = 0.0f;
            hi = -it->m_distAC;
            target = hi;
        }
        if (!(lo > len || len > hi))
            continue;

        const float invA = 1.0f / a.m_mass;
        const float invC = 1.0f / c.m_mass;
        const float sum = invA + invC;
        const float f = (len - target) / (len * sum);
        if (!(m_isClient && a.m_netControlled))
        {
            a.m_position.x += dx * f * invA;
            a.m_position.y += dy * f * invA;
            a.m_position.z += dz * f * invA;
        }
        if (!(m_isClient && c.m_netControlled))
        {
            c.m_position.x -= dx * f * invC;
            c.m_position.y -= dy * f * invC;
            c.m_position.z -= dz * f * invC;
        }

        // re-satisfy a-b
        const float ex = a.m_position.x - b.m_position.x;
        const float ey = a.m_position.y - b.m_position.y;
        const float ez = a.m_position.z - b.m_position.z;
        const float len2 = sqrtf(ez * ez + ey * ey + ex * ex);
        if (len2 > 0.0001f)
        {
            const float f2 = (len2 - it->m_distAB) / (len2 * sum);
            if (!(m_isClient && b.m_netControlled))
            {
                b.m_position.x += ex * f2 * invC;
                b.m_position.y += ey * f2 * invC;
                b.m_position.z += ez * f2 * invC;
            }
            if (!(m_isClient && a.m_netControlled))
            {
                a.m_position.x -= ex * f2 * invA;
                a.m_position.y -= ey * f2 * invA;
                a.m_position.z -= ez * f2 * invA;
            }

            // re-satisfy c-b
            const float gx = b.m_position.x - c.m_position.x;
            const float gy = b.m_position.y - c.m_position.y;
            const float gz = b.m_position.z - c.m_position.z;
            const float len3 = sqrtf(gz * gz + gy * gy + gx * gx);
            if (0.0001f < len3)
            {
                const float f3 = (len3 - it->m_distBC) / (len3 * (invC + invC));
                if (!(m_isClient && c.m_netControlled))
                {
                    c.m_position.x += gx * f3 * invC;
                    c.m_position.y += gy * f3 * invC;
                    c.m_position.z += gz * f3 * invC;
                }
                if (!(m_isClient && b.m_netControlled))
                {
                    b.m_position.x -= gx * f3 * invC;
                    b.m_position.y -= gy * f3 * invC;
                    b.m_position.z -= gz * f3 * invC;
                }
            }
        }
    }
#endif
}


// Clamps thigh swing and forward shin angle for both legs, applying corrections along each leg's side axis.

void RagDoll::checkLegAngularConstraints()
{
    // [CHOSEN, not recovered] A hung body's legs are pinned; retail's knee push would pull against the pins.
    if (m_legsHeld && hasPins())
        return;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 08344930..08344E98: cross products and both dot products consume
    // live intermediates; each normalization has its own comparison width.
    using namespace constraint_arithmetic;
    const Vec3 forward=getForward();
    const Vec3 right=getRight();
    for (int bone : {1,6}) {
        const int ia=m_template->findParticleIndex(bone);
        const int ib=m_template->findParticleIndex(bone+1);
        const int ic=m_template->findParticleIndex(bone+3);
        Particle& a=m_particles[ia];
        Particle& b=m_particles[ib];
        Particle& c=m_particles[ic];
        const Vector delta{sub(wide(b.m_position.x),wide(a.m_position.x)),
            sub(wide(b.m_position.y),wide(a.m_position.y)),sub(wide(b.m_position.z),wide(a.m_position.z))};
        const Vector cross{sub(mul(wide(right.y),delta.z),mul(wide(right.z),delta.y)),
            sub(mul(wide(right.z),delta.x),mul(delta.z,wide(right.x))),
            sub(mul(wide(right.x),delta.y),mul(wide(right.y),delta.x))};
        const Vec3 side=normalised(cross,false);
        const Vec3 leg=normalised(delta,true);
        const Real dot=add(add(mul(wide(forward.y),wide(leg.y)),mul(wide(forward.x),wide(leg.x))),mul(wide(forward.z),wide(leg.z)));
        Real correction=wide(0);
        const Real factor=wide(*rd_legForwardFactor);
        if (factor!=wide(0)) {
            if (greater(wide(*rd_legBackAngle),dot)) correction=mul(sub(wide(*rd_legBackAngle),dot),factor);
            else if (greater(dot,wide(*rd_legForwardAngle))) correction=mul(sub(wide(*rd_legForwardAngle),dot),factor);
        }
        if (correction!=wide(0)) legMove(a.m_position,b.m_position,side,correction,true);
        if (*rd_legPointForwardFactor!=0.0f) {
            const Vec3 shin=normalised({sub(wide(c.m_position.x),wide(b.m_position.x)),
                sub(wide(c.m_position.y),wide(b.m_position.y)),sub(wide(c.m_position.z),wide(b.m_position.z))},false);
            const Real dot2=-add(add(mul(wide(shin.y),wide(side.y)),mul(wide(shin.x),wide(side.x))),mul(wide(shin.z),wide(side.z)));
            if (greater(wide(*rd_legPointForwardAngle),dot2)) {
                const Real k=mul(sub(wide(*rd_legPointForwardAngle),dot2),wide(*rd_legPointForwardFactor));
                legMove(b.m_position,c.m_position,side,k,false);
            }
        }
    }
#else
    static const int leg[2] = { 1, 6 };

    const Vec3 forward = getForward();
    const Vec3 right = getRight();

    for (int i = 0; i < 2; ++i)
    {
        const int bone = leg[i];
        Particle& a = m_particles[m_template->findParticleIndex(bone)];
        Particle& b = m_particles[m_template->findParticleIndex(bone + 1)];
        Particle& c = m_particles[m_template->findParticleIndex(bone + 3)];

        const float lx = b.m_position.x - a.m_position.x;
        const float ly = b.m_position.y - a.m_position.y;
        const float lz = b.m_position.z - a.m_position.z;

        Vec3 side;                                          // right x leg
        side.x = right.y * lz - right.z * ly;
        side.y = right.z * lx - lz * right.x;
        side.z = right.x * ly - right.y * lx;
        normalizeShipped(side);

        Vec3 legN;
        setVec(legN, lx, ly, lz);
        normalizeShipped(legN);

        const float d = forward.z * legN.z + forward.y * legN.y + forward.x * legN.x;
        // [CHOSEN, not recovered] Both leg corrections move particles once per constraint round, which
        // adds up like an acceleration: off retail they are scaled by the step ratio squared.
        float nudgeScale = 1.0f;
        if (ragdoll_settings::enabled(ragdoll_settings::SW_LEG_NUDGE) && !hfe::tickrate::isRetailRate())
            nudgeScale = ragdollStepRatio() * ragdollStepRatio();
        // [CHOSEN, not recovered] The hip limits replace the thigh clamp, the knee hinge the nudge.
        const float factor = anatomyActive(ragdoll_settings::SW_HIP_LIMITS) ? 0.0f : *rd_legForwardFactor * nudgeScale;
        float correction = 0.0f;
        if (factor != 0.0f)
        {
            if (*rd_legBackAngle > d)
                correction = (*rd_legBackAngle - d) * factor;
            else if (d > *rd_legForwardAngle)
                correction = (*rd_legForwardAngle - d) * factor;
        }
        if (correction != 0.0f)
        {
            const float px = side.x * correction;
            const float py = side.y * correction;
            const float pz = side.z * correction;
            a.m_position.x -= px; a.m_position.y -= py; a.m_position.z -= pz;
            b.m_position.x += px; b.m_position.y += py; b.m_position.z += pz;
        }

        const float factor2 = anatomyActive(ragdoll_settings::SW_KNEE_HINGE) ? 0.0f
                                                                             : *rd_legPointForwardFactor * nudgeScale;
        if (factor2 != 0.0f)
        {
            Vec3 shin;
            shin.x = c.m_position.x - b.m_position.x;
            shin.y = c.m_position.y - b.m_position.y;
            shin.z = c.m_position.z - b.m_position.z;
            normalizeShipped(shin);
            const float d2 = -(shin.y * side.y + shin.x * side.x + shin.z * side.z);
            if (*rd_legPointForwardAngle > d2)
            {
                const float k = (*rd_legPointForwardAngle - d2) * factor2;
                const float px = side.x * k;
                const float py = side.y * k;
                const float pz = side.z * k;
                b.m_position.x += px; b.m_position.y += py; b.m_position.z += pz;
                c.m_position.x -= px; c.m_position.y -= py; c.m_position.z -= pz;
            }
        }
    }
#endif
}


// Separates endpoints until the dihedral sum reaches its target, then restores a-b, c-d, and b-c distances.
// Each correction remains nested in the preceding nondegenerate branch.

void RagDoll::checkDihedralAngleConstraints()
{
    if (deathModelOn())                             // [CHOSEN] they throw a lying body up
        return;
    if (!*rd_useAngularConstraints)
        return;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 08344EA0..08345699: inverse B/C spill immediately; A/D survive live
    // until a sqrtf fallback needs to preserve them across its call.
    using namespace constraint_arithmetic;
    const Real epsilon=wide(0.0001f);
    for (auto& constraint : m_template->m_dihedralAngleConstraints) {
        Particle& a=m_particles[constraint.m_a];
        Particle& b=m_particles[constraint.m_b];
        Particle& c=m_particles[constraint.m_c];
        Particle& d=m_particles[constraint.m_d];
        const Pair w=dihedral(a.m_position,b.m_position,c.m_position,d.m_position);
        if (greaterEqual(epsilon,w.length) || !greater(wide(constraint.m_targetAD),w.length)) continue;
        const float inverseB=store(div(wide(1),wide(b.m_mass)));
        Real inverseA=div(wide(1),wide(a.m_mass));
        const float inverseC=store(div(wide(1),wide(c.m_mass)));
        Real inverseD=div(wide(1),wide(d.m_mass));
        const Real f=factor(w.length,constraint.m_targetAD,inverseA,inverseD);
        if (!(m_isClient && a.m_netControlled)) move(a.m_position,w.delta,f,inverseA,false);
        // ELF 083450E4..083450EE tests C's network flag for this D update.
        if (!(m_isClient && c.m_netControlled)) move(d.m_position,w.delta,f,inverseD,true);

        const Pair ab=pair(b.m_position,a.m_position,&inverseA,&inverseD);
        if (greaterEqual(epsilon,ab.length)) continue;
        const Real fab=factor(ab.length,constraint.m_distAB,wide(inverseB),inverseA);
        if (!(m_isClient && b.m_netControlled)) move(b.m_position,ab.delta,fab,wide(inverseB),false);
        if (!(m_isClient && a.m_netControlled)) move(a.m_position,ab.delta,fab,inverseA,true);

        const Pair cd=pair(d.m_position,c.m_position,&inverseD,nullptr,nullptr,true);
        if (greaterEqual(epsilon,cd.length)) continue;
        const Real fcd=factor(cd.length,constraint.m_distCD,wide(inverseC),inverseD);
        if (!(m_isClient && d.m_netControlled)) move(d.m_position,cd.delta,fcd,inverseD,false);
        if (!(m_isClient && c.m_netControlled)) move(c.m_position,cd.delta,fcd,wide(inverseC),true);

        const Pair bc=pair(c.m_position,b.m_position);
        if (greaterEqual(epsilon,bc.length)) continue;
        const Real fbc=factor(bc.length,constraint.m_distBC,wide(inverseB),wide(inverseC));
        if (!(m_isClient && c.m_netControlled)) move(c.m_position,bc.delta,fbc,wide(inverseC),false);
        if (!(m_isClient && b.m_netControlled)) move(b.m_position,bc.delta,fbc,wide(inverseB),true);
    }
#else
    std::list<RagDollTemplate::DihedralAngleConstraint>& constraints = m_template->m_dihedralAngleConstraints;
    for (std::list<RagDollTemplate::DihedralAngleConstraint>::iterator it = constraints.begin();
         it != constraints.end(); ++it)
    {
        // [CHOSEN, not recovered] The two dihedrals that end in an ankle belong to the retail knee rule.
        if (anatomyActive(ragdoll_settings::SW_KNEE_HINGE))
        {
            const int last = m_template->findBoneIndex(it->m_d);
            if (last == 4 || last == 9)
                continue;
        }
        Particle& a = m_particles[it->m_a];
        Particle& b = m_particles[it->m_b];
        Particle& c = m_particles[it->m_c];
        Particle& d = m_particles[it->m_d];

        const float wy = d.m_position.y - c.m_position.y + b.m_position.y - a.m_position.y;
        const float wx = d.m_position.x - c.m_position.x + b.m_position.x - a.m_position.x;
        const float wz = d.m_position.z - c.m_position.z + b.m_position.z - a.m_position.z;
        const float len = sqrtf(wz * wz + wy * wy + wx * wx);
        if (len <= 0.0001f)
            continue;
        const float target = it->m_targetAD;
        if (!(target > len))
            continue;

        const float invB = 1.0f / b.m_mass;
        const float invC = 1.0f / c.m_mass;
        const float invD = 1.0f / d.m_mass;
        const float invA = 1.0f / a.m_mass;
        const float f = (len - target) / (len * (invA + invD));
        if (!(m_isClient && a.m_netControlled))
        {
            a.m_position.x += wx * f * invA;
            a.m_position.y += wy * f * invA;
            a.m_position.z += wz * f * invA;
        }
        if (!(m_isClient && d.m_netControlled))
        {
            d.m_position.x -= wx * f * invD;
            d.m_position.y -= wy * f * invD;
            d.m_position.z -= wz * f * invD;
        }

        // re-satisfy a-b
        const float ex = a.m_position.x - b.m_position.x;
        const float ey = a.m_position.y - b.m_position.y;
        const float ez = a.m_position.z - b.m_position.z;
        const float len1 = sqrtf(ez * ez + ey * ey + ex * ex);
        if (len1 <= 0.0001f)
            continue;
        const float f1 = (len1 - it->m_distAB) / (len1 * (invB + invA));
        if (!(m_isClient && b.m_netControlled))
        {
            b.m_position.x += ex * f1 * invB;
            b.m_position.y += ey * f1 * invB;
            b.m_position.z += ez * f1 * invB;
        }
        if (!(m_isClient && a.m_netControlled))
        {
            a.m_position.x -= ex * f1 * invA;
            a.m_position.y -= ey * f1 * invA;
            a.m_position.z -= ez * f1 * invA;
        }

        // re-satisfy c-d
        const float gx = c.m_position.x - d.m_position.x;
        const float gy = c.m_position.y - d.m_position.y;
        const float gz = c.m_position.z - d.m_position.z;
        const float len2 = sqrtf(gz * gz + gy * gy + gx * gx);
        if (!(0.0001f < len2))
            continue;
        const float f2 = (len2 - it->m_distCD) / (len2 * (invC + invD));
        if (!(m_isClient && d.m_netControlled))
        {
            d.m_position.x += gx * f2 * invD;
            d.m_position.y += gy * f2 * invD;
            d.m_position.z += gz * f2 * invD;
        }
        if (!(m_isClient && c.m_netControlled))
        {
            c.m_position.x -= gx * f2 * invC;
            c.m_position.y -= gy * f2 * invC;
            c.m_position.z -= gz * f2 * invC;
        }

        // re-satisfy b-c
        const float hx = b.m_position.x - c.m_position.x;
        const float hy = b.m_position.y - c.m_position.y;
        const float hz = b.m_position.z - c.m_position.z;
        const float len3 = sqrtf(hz * hz + hy * hy + hx * hx);
        if (!(0.0001f < len3))
            continue;
        const float f3 = (len3 - it->m_distBC) / (len3 * (invB + invC));
        if (!(m_isClient && c.m_netControlled))
        {
            c.m_position.x += hx * f3 * invC;
            c.m_position.y += hy * f3 * invC;
            c.m_position.z += hz * f3 * invC;
        }
        if (!(m_isClient && b.m_netControlled))
        {
            b.m_position.x -= hx * f3 * invB;
            b.m_position.y -= hy * f3 * invB;
            b.m_position.z -= hz * f3 * invB;
        }
    }
#endif
}


// [CHOSEN, not recovered] Step 2: anatomical joint limits. Retail keeps the joints with distance
// constraints that have no direction: a knee can fold either way unless the "point forward" nudge
// holds it bent, a later maximum line overwrites the minimum of knees and elbows, and the hips are held
// almost straight. These limits have a direction and a range. A correction moves the position and the
// history alike, so it adds no speed, and then removes the speed that runs further into the limit.
// Momentum is shared by mass. Values: ragdoll_settings::Tuning (ragDoll.openbf2* commands).

// False for a switch that is off, a hanging body (the parachute code tunes that swing) and a template
// without the thirteen particles these limits are written for.
bool RagDoll::anatomyActive(int ragdollSwitch) const
{
    if (!*rd_useAngularConstraints
        || !ragdoll_settings::enabled(static_cast<ragdoll_settings::Switch>(ragdollSwitch)) || hasPins())
        return false;
    static const int bones[13] = { 1, 2, 4, 6, 7, 9, 15, 16, 19, 31, 32, 34, 47 };
    for (int i = 0; i < 13; ++i)
        if (m_template->findParticleIndex(bones[i]) < 0)
            return false;
    return true;
}

// The retail angle constraints (a, b, c as particle indices) that an active limit replaces.
bool RagDoll::replacesAngle(int a, int b, int c) const
{
    const int ba = m_template->findBoneIndex(a);
    const int bb = m_template->findBoneIndex(b);
    const int bc = m_template->findBoneIndex(c);
    if ((ba == 1 && bb == 2 && bc == 4) || (ba == 6 && bb == 7 && bc == 9))
        return anatomyActive(ragdoll_settings::SW_KNEE_HINGE);
    if ((ba == 15 && bb == 16 && bc == 19) || (ba == 31 && bb == 32 && bc == 34))
        return anatomyActive(ragdoll_settings::SW_ELBOW_LIMIT);
    if ((ba == 31 && bb == 6 && bc == 7) || (ba == 15 && bb == 1 && bc == 2)
        || (ba == 1 && bb == 6 && bc == 7) || (ba == 6 && bb == 1 && bc == 2))
        return anatomyActive(ragdoll_settings::SW_HIP_LIMITS);
    return false;
}

// 0 for a particle a client takes from the network.
float RagDoll::invMass(const Particle& p) const
{
    return (m_isClient && p.m_netControlled) ? 0.0f : 1.0f / p.m_mass;
}

// Moves the tip by `error` relative to a two-bone joint: pivot is the joint, base the other end of the
// upper bone, ratio = lower length / upper length. The weights 1, -(1 + ratio) and ratio give no net
// force and no net turning moment. `rate` (degrees per second) caps the correction of one call.
void RagDoll::limitSegment(Particle& tip, Particle& pivot, Particle& base, const Vec3& error, float ratio,
                           float rate)
{
    const float wTip = invMass(tip);
    const float wPivot = invMass(pivot);
    const float wBase = invMass(base);
    const float gPivot = -(1.0f + ratio);
    const float den = wTip + gPivot * gPivot * wPivot + ratio * ratio * wBase;
    const float size = vecLength(error);
    if (den <= 0.0f || size <= 1e-6f)
        return;

    float share = 1.0f;
    const float cap = rate * kDegToRad * m_solveStep * vecLength(vecSub(tip.m_position, pivot.m_position));
    if (size > cap && cap > 0.0f)
        share = cap / size;

    Particle* const part[3] = { &tip, &pivot, &base };
    const float weight[3] = { wTip, gPivot * wPivot, ratio * wBase };
    const float gradient[3] = { 1.0f, gPivot, ratio };
    for (int i = 0; i < 3; ++i)
    {
        const Vec3 move = vecScale(error, share * weight[i] / den);
        part[i]->m_position = vecAdd(part[i]->m_position, move);
        part[i]->m_oldPosition = vecAdd(part[i]->m_oldPosition, move);
    }

    const Vec3 normal = vecScale(error, 1.0f / size);
    float speed = 0.0f;                                  // displacement per step along the correction
    for (int i = 0; i < 3; ++i)
        speed += gradient[i] * vecDot(vecSub(part[i]->m_position, part[i]->m_oldPosition), normal);
    if (speed >= 0.0f)
        return;
    for (int i = 0; i < 3; ++i)
    {
        const Vec3 change = vecScale(normal, -speed * weight[i] / den);
        part[i]->m_oldPosition = vecSub(part[i]->m_oldPosition, change);
        part[i]->m_lastMove = vecAdd(part[i]->m_lastMove, change);
    }
}

// Moves a limb particle (a knee, the head) by `error` against the trunk (hips 1, 6 and shoulders 15, 31)
// taken as one rigid body: the same impulse turns and shifts the trunk the other way at that point, so
// linear and angular momentum stay. On a client the trunk comes from the network and only the limb moves.
void RagDoll::limitAgainstTrunk(Particle& knee, float lever_, const Vec3& error, float stiffness, float rate)
{
    static const int trunkBones[4] = { 1, 6, 15, 31 };
    Particle* trunk[4];
    bool trunkFree = true;
    float mass = 0.0f;
    Vec3 centre;
    setVec(centre, 0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        trunk[i] = &m_particles[m_template->findParticleIndex(trunkBones[i])];
        if (m_isClient && trunk[i]->m_netControlled)
            trunkFree = false;
        mass += trunk[i]->m_mass;
        centre = vecAdd(centre, vecScale(trunk[i]->m_position, trunk[i]->m_mass));
    }
    if (mass <= 0.0f)
        return;
    centre = vecScale(centre, 1.0f / mass);

    Vec3 arm[4];
    Mat3 inertia;
    setVec(inertia.c0, 0.0f, 0.0f, 0.0f);
    setVec(inertia.c1, 0.0f, 0.0f, 0.0f);
    setVec(inertia.c2, 0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        arm[i] = vecSub(trunk[i]->m_position, centre);
        const Vec3& r = arm[i];
        const float m = trunk[i]->m_mass;
        const float rr = vecDot(r, r);
        Vec3 column;
        setVec(column, m * (rr - r.x * r.x), -m * r.y * r.x, -m * r.z * r.x);
        inertia.c0 = vecAdd(inertia.c0, column);
        setVec(column, -m * r.x * r.y, m * (rr - r.y * r.y), -m * r.z * r.y);
        inertia.c1 = vecAdd(inertia.c1, column);
        setVec(column, -m * r.x * r.z, -m * r.y * r.z, m * (rr - r.z * r.z));
        inertia.c2 = vecAdd(inertia.c2, column);
    }
    Mat3 invInertia;
    if (!inertia.invert(invInertia))
        return;

    const float wKnee = invMass(knee);
    const Vec3 lever = vecSub(knee.m_position, centre);
    // How the knee moves against the trunk's knee point for a unit impulse along each axis.
    Mat3 response;
    Vec3* const column[3] = { &response.c0, &response.c1, &response.c2 };
    for (int axis = 0; axis < 3; ++axis)
    {
        Vec3 unit;
        setVec(unit, axis == 0 ? 1.0f : 0.0f, axis == 1 ? 1.0f : 0.0f, axis == 2 ? 1.0f : 0.0f);
        Vec3 d = vecScale(unit, wKnee + (trunkFree ? 1.0f / mass : 0.0f));
        if (trunkFree)
            d = vecAdd(d, vecCross(invInertia.times(vecCross(lever, unit)), lever));
        *column[axis] = d;
    }
    Mat3 invResponse;
    if (!response.invert(invResponse))
        return;

    const float size = vecLength(error);
    if (size <= 1e-6f)
        return;
    float share = 1.0f;
    if (stiffness < 1.0f)
        share = 1.0f - powf(1.0f - stiffness, m_solveStep / *rd_dT);
    const float cap = rate * kDegToRad * m_solveStep * lever_;
    if (size * share > cap && cap > 0.0f)
        share = cap / size;

    // A correction: positions and history move alike.
    const Vec3 impulse = invResponse.times(vecScale(error, share));
    const Vec3 kneeMove = vecScale(impulse, wKnee);
    knee.m_position = vecAdd(knee.m_position, kneeMove);
    knee.m_oldPosition = vecAdd(knee.m_oldPosition, kneeMove);
    if (trunkFree)
    {
        const Vec3 turn = invInertia.times(vecCross(lever, impulse));
        for (int i = 0; i < 4; ++i)
        {
            const Vec3 move = vecScale(vecAdd(vecScale(impulse, 1.0f / mass), vecCross(turn, arm[i])), -1.0f);
            trunk[i]->m_position = vecAdd(trunk[i]->m_position, move);
            trunk[i]->m_oldPosition = vecAdd(trunk[i]->m_oldPosition, move);
        }
    }

    // Remove the speed of the knee, against the trunk, that runs further into the limit.
    const Vec3 normal = vecScale(error, 1.0f / size);
    Vec3 trunkSpeed;                                     // the trunk's step displacement at the knee
    if (trunkFree)
    {
        Vec3 mean;
        setVec(mean, 0.0f, 0.0f, 0.0f);
        for (int i = 0; i < 4; ++i)
            mean = vecAdd(mean, vecScale(vecSub(trunk[i]->m_position, trunk[i]->m_oldPosition), trunk[i]->m_mass / mass));
        Vec3 momentum;
        setVec(momentum, 0.0f, 0.0f, 0.0f);
        for (int i = 0; i < 4; ++i)
        {
            const Vec3 relative = vecSub(vecSub(trunk[i]->m_position, trunk[i]->m_oldPosition), mean);
            momentum = vecAdd(momentum, vecScale(vecCross(arm[i], relative), trunk[i]->m_mass));
        }
        trunkSpeed = vecAdd(mean, vecCross(invInertia.times(momentum), lever));
    }
    else
    {
        trunkSpeed = vecScale(vecAdd(vecSub(trunk[0]->m_position, trunk[0]->m_oldPosition),
                                     vecSub(trunk[1]->m_position, trunk[1]->m_oldPosition)), 0.5f);
    }
    const float speed = vecDot(vecSub(vecSub(knee.m_position, knee.m_oldPosition), trunkSpeed), normal);
    const float along = vecDot(normal, response.times(normal));
    if (speed >= 0.0f || along <= 0.0f)
        return;
    const Vec3 stop = vecScale(normal, -speed / along);
    const Vec3 kneeChange = vecScale(stop, wKnee);
    knee.m_oldPosition = vecSub(knee.m_oldPosition, kneeChange);
    knee.m_lastMove = vecAdd(knee.m_lastMove, kneeChange);
    if (trunkFree)
    {
        const Vec3 turn = invInertia.times(vecCross(lever, stop));
        for (int i = 0; i < 4; ++i)
        {
            const Vec3 change = vecScale(vecAdd(vecScale(stop, 1.0f / mass), vecCross(turn, arm[i])), -1.0f);
            trunk[i]->m_oldPosition = vecSub(trunk[i]->m_oldPosition, change);
            trunk[i]->m_lastMove = vecAdd(trunk[i]->m_lastMove, change);
        }
    }
}

// Thigh range in the pelvis frame: right = hip 1 - hip 6, up = hips to shoulders, forward = up x right.
void RagDoll::checkHipLimits()
{
    if (!anatomyActive(ragdoll_settings::SW_HIP_LIMITS))
        return;
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();
    float hipFlex = tune.hipFlex, hipIn = tune.hipIn, hipOut = tune.hipOut;
    // [CHOSEN, not recovered] SW_HIP_TIGHT. The narrow ranges take over gradually: a body that dies
    // crouched or prone starts outside them, and an immediate correction would kick the legs.
    if (ragdoll_settings::enabled(ragdoll_settings::SW_HIP_TIGHT))
    {
        const float share = tune.hipTightTime > 0.0f ? clampf(m_age / tune.hipTightTime, 0.0f, 1.0f) : 1.0f;
        if (tune.hipTightFlex < hipFlex)
            hipFlex += (tune.hipTightFlex - hipFlex) * share;
        if (tune.hipTightIn < hipIn)
            hipIn += (tune.hipTightIn - hipIn) * share;
        if (tune.hipTightOut < hipOut)
            hipOut += (tune.hipTightOut - hipOut) * share;
    }
    static const int hips[2] = { 1, 6 };
    for (int side = 0; side < 2; ++side)
    {
        const Vec3 right = getRight();
        const Particle& h1 = m_particles[m_template->findParticleIndex(1)];
        const Particle& h6 = m_particles[m_template->findParticleIndex(6)];
        const Particle& s15 = m_particles[m_template->findParticleIndex(15)];
        const Particle& s31 = m_particles[m_template->findParticleIndex(31)];
        Vec3 up = vecScale(vecSub(vecAdd(s15.m_position, s31.m_position), vecAdd(h1.m_position, h6.m_position)), 0.5f);
        up = vecSub(up, vecScale(right, vecDot(up, right)));
        normalizeShipped(up);
        const Vec3 forward = vecCross(up, right);
        const Vec3 down = vecScale(up, -1.0f);
        const Vec3 outward = vecScale(right, side == 0 ? 1.0f : -1.0f);

        const Particle& hip = m_particles[m_template->findParticleIndex(hips[side])];
        Particle& knee = m_particles[m_template->findParticleIndex(hips[side] + 1)];
        const Vec3 thigh = vecSub(knee.m_position, hip.m_position);
        const float length = vecLength(thigh);
        if (length <= 1e-4f)
            continue;
        const Vec3 t = vecScale(thigh, 1.0f / length);

        const float alongDown = vecDot(t, down);
        const float alongForward = vecDot(t, forward);
        const float sagittal = sqrtf(alongDown * alongDown + alongForward * alongForward);
        const float spread = asinf(clampf(vecDot(t, outward), -1.0f, 1.0f)) / kDegToRad;
        const float spreadWanted = clampf(spread, -hipIn, hipOut);
        const float flex = atan2f(alongForward, alongDown) / kDegToRad;
        float flexWanted = flex;
        if (sagittal > 0.3f)                             // near the side axis the flexion has no meaning
            flexWanted = flex < -130.0f ? hipFlex : clampf(flex, -tune.hipExtension, hipFlex);
        if (flexWanted == flex && spreadWanted == spread)
            continue;

        Vec3 plane = down;
        if (sagittal > 1e-4f)
            plane = vecAdd(vecScale(down, cosf(flexWanted * kDegToRad)), vecScale(forward, sinf(flexWanted * kDegToRad)));
        const Vec3 wanted = vecAdd(vecScale(plane, cosf(spreadWanted * kDegToRad)),
                                   vecScale(outward, sinf(spreadWanted * kDegToRad)));
        // [CHOSEN, not recovered] SW_HIP_TIGHT: a slower correction, so a leg is not seen to jump.
        float hipRate = tune.hipRate;
        if (ragdoll_settings::enabled(ragdoll_settings::SW_HIP_TIGHT) && tune.hipTightRate < hipRate)
            hipRate = tune.hipTightRate;
        limitAgainstTrunk(knee, vecLength(vecSub(knee.m_position, hip.m_position)), vecSub(vecScale(wanted, length), thigh),
                          ragdoll_settings::tuning().hipStiffness, hipRate);
    }
}

// The knee bends one way: seen along right x thigh (forward for a hanging leg), the ankle goes back.
void RagDoll::checkKneeHinges()
{
    if (!anatomyActive(ragdoll_settings::SW_KNEE_HINGE))
        return;
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();
    const float kneeSide = tune.kneeSide;
    const float kneeFlex = tune.kneeFlex;
    // [CHOSEN, not recovered] A body that lies can come to rest with its knees or feet in the air: the
    // feet stay where friction holds them and the narrow hip spread does not let the leg fall sideways.
    // The raised leg's largest bend comes down slowly, so the leg opens and sinks.
    bool lying = false;
    float lieFlex = kneeFlex;
    if (tune.kneeLie < kneeFlex && m_age > 0.3f)
    {
        Vec3 right, up, forward, hipCentre, shoulders;
        int touching = 0;
        for (unsigned int bits = m_touching; bits; bits &= bits - 1)
            ++touching;
        lying = touching >= 2 && bodyFrame(right, up, forward, hipCentre, shoulders) && fabsf(up.y) < 0.5f;
        const float share = clampf((m_age - 0.3f) / tune.kneeLieTime, 0.0f, 1.0f);
        lieFlex = kneeFlex - (kneeFlex - tune.kneeLie) * share;
    }
    static const int hips[2] = { 1, 6 };
    for (int i = 0; i < 2; ++i)
    {
        Particle& hip = m_particles[m_template->findParticleIndex(hips[i])];
        Particle& knee = m_particles[m_template->findParticleIndex(hips[i] + 1)];
        Particle& ankle = m_particles[m_template->findParticleIndex(hips[i] + 3)];
        const Vec3 thigh = vecSub(knee.m_position, hip.m_position);
        const Vec3 shin = vecSub(ankle.m_position, knee.m_position);
        const float thighLength = vecLength(thigh);
        const float shinLength = vecLength(shin);
        if (thighLength <= 1e-4f || shinLength <= 1e-4f)
            continue;
        const Vec3 t = vecScale(thigh, 1.0f / thighLength);
        Vec3 side = vecCross(getRight(), t);
        if (vecLength(side) < 0.2f)                      // thigh along the side axis: no bend plane
            continue;
        normalizeShipped(side);
        Vec3 axis = vecCross(side, t);
        normalizeShipped(axis);
        const Vec3 s = vecScale(shin, 1.0f / shinLength);

        const float lateral = asinf(clampf(vecDot(s, axis), -1.0f, 1.0f)) / kDegToRad;
        const float lateralWanted = clampf(lateral, -kneeSide, kneeSide);
        const float flex = atan2f(-vecDot(s, side), vecDot(s, t)) / kDegToRad;
        // [CHOSEN, not recovered] a smallest bend, as retail has (about 30 degrees): a straight leg is drawn
        // bent back. It takes over gradually, so that a body that dies running is not kicked.
        const bool raised = lying && (knee.m_position.y - hip.m_position.y > 0.2f
                                      || ankle.m_position.y - hip.m_position.y > 0.2f);
        const float maxBend = raised ? lieFlex : kneeFlex;
        float minBend = tune.kneeMin < maxBend ? tune.kneeMin : maxBend;
        if (tune.kneeMinTime > 0.0f && m_age < tune.kneeMinTime)
            minBend *= m_age / tune.kneeMinTime;
        float flexWanted;
        if (flex < -150.0f)                              // far past straight means folded shut
            flexWanted = maxBend;
        else if (minBend > 0.0f && flex < minBend)
            flexWanted = minBend;
        else if (flex < -tune.kneeHyper)
            flexWanted = -tune.kneeHyper;
        else
            flexWanted = flex < maxBend ? flex : maxBend;
        if (flexWanted == flex && lateralWanted == lateral)
            continue;

        const Vec3 inPlane = vecSub(vecScale(t, cosf(flexWanted * kDegToRad)), vecScale(side, sinf(flexWanted * kDegToRad)));
        const Vec3 wanted = vecAdd(vecScale(inPlane, cosf(lateralWanted * kDegToRad)),
                                   vecScale(axis, sinf(lateralWanted * kDegToRad)));
        const float ratio = shinLength < 2.0f * thighLength ? shinLength / thighLength : 2.0f;
        // [CHOSEN, not recovered] a body on the ground corrects its knee faster, so that the ground and the
        // distance limits do not leave it past straight.
        float rate = m_touching != 0 && tune.kneeGroundRate > tune.kneeRate ? tune.kneeGroundRate : tune.kneeRate;
        // [CHOSEN, not recovered] At 1440 degrees per second a shin is seen to whip (testbed); the death
        // model holds the ground rate down.
        if (deathModelOn() && rate > tune.deathKneeRate)
            rate = tune.deathKneeRate;
        limitSegment(ankle, knee, hip, vecSub(vecScale(wanted, shinLength), shin), ratio, rate);
    }
}

namespace {

// [CHOSEN, not recovered] v turned by the shortest rotation that takes the unit vector a to b.
Vec3 turnedWith(const Vec3& a, const Vec3& b, const Vec3& v)
{
    const float c = vecDot(a, b);
    if (c < -0.999f)
        return v;
    const Vec3 k = vecCross(a, b);
    return vecAdd(vecAdd(vecScale(v, c), vecCross(k, v)), vecScale(k, vecDot(k, v) / (1.0f + c)));
}

// [CHOSEN, not recovered] SW_SHOULDER_LIMITS. The particles hold no twist, so the middle position of a
// shoulder is defined by where the elbow would bend: forward for an arm that hangs, carried along as
// the upper arm (unit vector t) swings. It is measured from an arm that points forward, out and down,
// so that the one direction without an answer is behind and above, where an arm cannot go.
bool armNeutralBend(const Vec3& t, const Vec3& outward, const Vec3& up, const Vec3& forward, Vec3& bend)
{
    Vec3 middle = vecAdd(vecScale(vecAdd(outward, forward), 0.5f), vecScale(up, -0.7f));
    normalizeShipped(middle);
    const Vec3 down = vecScale(up, -1.0f);
    bend = turnedWith(middle, t, turnedWith(down, middle, forward));
    bend = vecSub(bend, vecScale(t, vecDot(bend, t)));
    const float length = vecLength(bend);
    if (length <= 0.1f)
        return false;
    bend = vecScale(bend, 1.0f / length);
    return true;
}

// The bend direction d (unit, square to t), no further than limit degrees from the middle position.
Vec3 twistClamped(const Vec3& t, const Vec3& neutral, const Vec3& d, float limit, bool& clamped)
{
    const Vec3 side = vecCross(t, neutral);
    const float angle = atan2f(vecDot(d, side), vecDot(d, neutral)) / kDegToRad;
    const float wanted = clampf(angle, -limit, limit);
    clamped = wanted != angle;
    if (!clamped)
        return d;
    return vecAdd(vecScale(neutral, cosf(wanted * kDegToRad)), vecScale(side, sinf(wanted * kDegToRad)));
}

} // namespace

// [CHOSEN, not recovered] arm-torso collision (armTorsoWidth > 0). Retail has no collision between an arm and the trunk (its capsule
// constraint only separates the two thighs), so a falling arm goes through the chest. The trunk is an
// ellipse (half width armTorsoWidth, half depth armTorsoDepth) about the line from the hips to the
// shoulders, as far as the shoulders. A tested point inside it is moved out to the edge along the
// shape, with its old position moved the same way so that no speed is added.
void RagDoll::checkArmTorso()
{
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();
    if (tune.armTorsoWidth <= 0.0f || !anatomyActive(ragdoll_settings::SW_FIXES))
        return;
    Vec3 right, up, forward, hips, shoulders;
    if (!bodyFrame(right, up, forward, hips, shoulders))
        return;
    const float height = vecDot(vecSub(shoulders, hips), up);
    const float a = tune.armTorsoWidth;
    const float b = tune.armTorsoDepth;
    static const int shoulderBones[2] = { 15, 31 };
    for (int side = 0; side < 2; ++side)
    {
        const int bone = shoulderBones[side];
        Particle& shoulder = m_particles[m_template->findParticleIndex(bone)];
        Particle& elbow = m_particles[m_template->findParticleIndex(bone + 1)];
        Particle& hand = m_particles[m_template->findParticleIndex(bone == 15 ? 19 : 34)];
        // the tested points and how the move is shared: elbow, hand, forearm middle, upper arm middle
        for (int test = 0; test < 4; ++test)
        {
            Vec3 point;
            if (test == 0)
                point = elbow.m_position;
            else if (test == 1)
                point = hand.m_position;
            else if (test == 2)
                point = vecScale(vecAdd(elbow.m_position, hand.m_position), 0.5f);
            else
                point = vecScale(vecAdd(shoulder.m_position, elbow.m_position), 0.5f);
            const Vec3 rel = vecSub(point, hips);
            const float along = vecDot(rel, up);
            if (along < 0.0f || along > height)
                continue;
            float x = vecDot(rel, right);
            float z = vecDot(rel, forward);
            const float e = (x / a) * (x / a) + (z / b) * (z / b);
            if (e >= 1.0f)
                continue;
            float nx, nz;
            if (e < 1e-4f)
            {
                nx = (side == 0 ? 1.0f : -1.0f) * a;                // on the spine line: out to the arm's own side
                nz = 0.0f;
            }
            else
            {
                const float k = 1.0f / sqrtf(e);
                nx = x * k;
                nz = z * k;
            }
            const Vec3 move = vecAdd(vecScale(right, nx - x), vecScale(forward, nz - z));
            Particle* movers[2] = { 0, 0 };
            float share = 1.0f;
            if (test == 0)       { movers[0] = &elbow; }
            else if (test == 1)  { movers[0] = &hand; }
            else if (test == 2)  { movers[0] = &elbow; movers[1] = &hand; }
            else                 { movers[0] = &elbow; share = 2.0f; }   // the shoulder is trunk and stays
            for (int i = 0; i < 2; ++i)
            {
                if (!movers[i])
                    continue;
                const Vec3 m = vecScale(move, share);
                movers[i]->m_position = vecAdd(movers[i]->m_position, m);
                movers[i]->m_oldPosition = vecAdd(movers[i]->m_oldPosition, m);
            }
        }
    }
}

// [CHOSEN, not recovered] SW_SHOULDER_LIMITS: how far the upper arm may go behind the trunk and across
// the chest, and how far the elbow may turn about the upper arm (the shoulder's twist).
void RagDoll::checkShoulderLimits()
{
    if (!anatomyActive(ragdoll_settings::SW_SHOULDER_LIMITS))
        return;
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();
    static const int shoulders[2] = { 15, 31 };
    for (int side = 0; side < 2; ++side)
    {
        Vec3 right, up, forward, hipCentre, shoulderCentre;
        if (!bodyFrame(right, up, forward, hipCentre, shoulderCentre))
            return;
        const Vec3 outward = vecScale(right, side == 0 ? 1.0f : -1.0f);
        const int bone = shoulders[side];
        Particle& shoulder = m_particles[m_template->findParticleIndex(bone)];
        Particle& elbow = m_particles[m_template->findParticleIndex(bone + 1)];
        Particle& hand = m_particles[m_template->findParticleIndex(bone == 15 ? 19 : 34)];

        const Vec3 upper = vecSub(elbow.m_position, shoulder.m_position);
        const float upperLength = vecLength(upper);
        if (upperLength <= 1e-4f)
            continue;
        Vec3 t = vecScale(upper, 1.0f / upperLength);

        // swing
        const float ahead = vecDot(t, forward);
        const float away = vecDot(t, outward);
        const float aheadWanted = ahead > -sinf(tune.shoulderBack * kDegToRad) ? ahead
                                      : -sinf(tune.shoulderBack * kDegToRad);
        // behind the back the arm may hardly cross the trunk
        const float across = aheadWanted < 0.0f ? 10.0f : tune.shoulderAcross;
        const float awayWanted = away > -sinf(across * kDegToRad) ? away : -sinf(across * kDegToRad);
        if (aheadWanted != ahead || awayWanted != away)
        {
            const float rest = 1.0f - aheadWanted * aheadWanted - awayWanted * awayWanted;
            const float along = vecDot(t, up) < 0.0f ? -1.0f : 1.0f;
            Vec3 wanted = vecAdd(vecAdd(vecScale(forward, aheadWanted), vecScale(outward, awayWanted)),
                                 vecScale(up, along * sqrtf(rest > 0.0f ? rest : 0.0f)));
            normalizeShipped(wanted);
            ++m_tempArmSwing;                                     // [TEMP]
            limitAgainstTrunk(elbow, upperLength, vecSub(vecScale(wanted, upperLength), upper),
                              tune.hipStiffness, tune.hipTightRate);
            t = vecSub(elbow.m_position, shoulder.m_position);
            normalizeShipped(t);
        }

        // twist: only a bent elbow shows it
        const Vec3 lower = vecSub(hand.m_position, elbow.m_position);
        const float lowerLength = vecLength(lower);
        const float along = vecDot(lower, t);
        const Vec3 square = vecSub(lower, vecScale(t, along));
        const float bent = vecLength(square);
        if (lowerLength <= 1e-4f || bent <= 0.35f * lowerLength)
            continue;
        Vec3 neutral;
        if (!armNeutralBend(t, outward, up, forward, neutral))
            continue;
        bool clamped = false;
        const Vec3 bend = twistClamped(t, neutral, vecScale(square, 1.0f / bent), tune.shoulderTwist, clamped);
        if (!clamped)
            continue;
        ++m_tempArmTwist;                                         // [TEMP]
        const Vec3 tempSide = vecCross(t, neutral);               // [TEMP]
        const float tempTwist = fabsf(atan2f(vecDot(square, tempSide), vecDot(square, neutral))) / kDegToRad;   // [TEMP]
        if (tempTwist > m_tempArmTwistMax)                        // [TEMP]
            m_tempArmTwistMax = tempTwist;                        // [TEMP]
        const Vec3 wanted = vecAdd(vecScale(t, along), vecScale(bend, bent));
        const float ratio = lowerLength < 2.0f * upperLength ? lowerLength / upperLength : 2.0f;
        limitSegment(hand, elbow, shoulder, vecSub(wanted, lower), ratio, tune.elbowRate);
    }
}

// Elbows get a range only: which way an arm may bend depends on its twist, which particles do not hold.
// The bend limit is a smallest shoulder-hand distance.
void RagDoll::checkElbowLimits()
{
    if (!anatomyActive(ragdoll_settings::SW_ELBOW_LIMIT))
        return;
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();
    static const int shoulders[2] = { 15, 31 };
    for (int i = 0; i < 2; ++i)
    {
        const int shoulderBone = shoulders[i];
        const int elbowBone = shoulderBone + 1;
        const int handBone = shoulderBone == 15 ? 19 : 34;
        Particle& shoulder = m_particles[m_template->findParticleIndex(shoulderBone)];
        Particle& hand = m_particles[m_template->findParticleIndex(handBone)];
        const float upper = m_template->getBoneDistance(shoulderBone, elbowBone);
        const float lower = m_template->getBoneDistance(elbowBone, handBone);
        const float smallest = sqrtf(upper * upper + lower * lower
                                     - 2.0f * upper * lower * cosf((180.0f - tune.elbowFlex) * kDegToRad));
        const Vec3 span = vecSub(hand.m_position, shoulder.m_position);
        const float length = vecLength(span);
        if (length <= 1e-4f || length >= smallest)
            continue;
        const float wShoulder = invMass(shoulder);
        const float wHand = invMass(hand);
        const float den = wShoulder + wHand;
        if (den <= 0.0f)
            continue;
        const Vec3 normal = vecScale(span, 1.0f / length);
        float size = smallest - length;
        const float cap = tune.elbowRate * kDegToRad * m_solveStep * lower;
        if (size > cap && cap > 0.0f)
            size = cap;
        const Vec3 handMove = vecScale(normal, size * wHand / den);
        const Vec3 shoulderMove = vecScale(normal, -size * wShoulder / den);
        hand.m_position = vecAdd(hand.m_position, handMove);
        hand.m_oldPosition = vecAdd(hand.m_oldPosition, handMove);
        shoulder.m_position = vecAdd(shoulder.m_position, shoulderMove);
        shoulder.m_oldPosition = vecAdd(shoulder.m_oldPosition, shoulderMove);

        const float speed = vecDot(vecSub(vecSub(hand.m_position, hand.m_oldPosition),
                                          vecSub(shoulder.m_position, shoulder.m_oldPosition)), normal);
        if (speed >= 0.0f)
            continue;
        const Vec3 handChange = vecScale(normal, -speed * wHand / den);
        const Vec3 shoulderChange = vecScale(normal, speed * wShoulder / den);
        hand.m_oldPosition = vecSub(hand.m_oldPosition, handChange);
        hand.m_lastMove = vecAdd(hand.m_lastMove, handChange);
        shoulder.m_oldPosition = vecSub(shoulder.m_oldPosition, shoulderChange);
        shoulder.m_lastMove = vecAdd(shoulder.m_lastMove, shoulderChange);
    }
}

// A collision stops the particle (old = position) but the averaged integrator still holds half of the
// last move, also its part into the surface. Remove that part, and a share of the part along it.
// [CHOSEN, not recovered] The body axes of step 3: right = hip 6 to hip 1, up = hips to shoulders
// (square to right), forward = up x right. False without the 13 retail particles.
bool RagDoll::bodyFrame(Vec3& right, Vec3& up, Vec3& forward, Vec3& hips, Vec3& shoulders) const
{
    static const int bones[13] = { 1, 6, 15, 31, 2, 4, 7, 9, 16, 19, 32, 34, 47 };
    int index[13];
    for (int i = 0; i < 13; ++i)
    {
        index[i] = m_template->findParticleIndex(bones[i]);
        if (index[i] < 0 || index[i] >= static_cast<int>(m_particles.size()))
            return false;
    }
    hips = vecScale(vecAdd(m_particles[index[0]].m_position, m_particles[index[1]].m_position), 0.5f);
    shoulders = vecScale(vecAdd(m_particles[index[2]].m_position, m_particles[index[3]].m_position), 0.5f);
    right = vecSub(m_particles[index[0]].m_position, m_particles[index[1]].m_position);
    const float width = vecLength(right);
    if (width <= 1e-4f)
        return false;
    right = vecScale(right, 1.0f / width);
    up = vecSub(shoulders, hips);
    up = vecSub(up, vecScale(right, vecDot(up, right)));
    const float height = vecLength(up);
    if (height <= 1e-4f)
        return false;
    up = vecScale(up, 1.0f / height);
    forward = vecCross(up, right);
    return true;
}

namespace {

inline bool isLegBone(int bone) { return bone == 2 || bone == 4 || bone == 7 || bone == 9; }
inline bool isHeldBone(int bone)
{
    return isLegBone(bone) || bone == 16 || bone == 19 || bone == 32 || bone == 34 || bone == 47;
}

} // namespace

// [CHOSEN, not recovered] The shape of the body as the animation left it at death. Both server and client
// take it from their own skeleton; nothing is sent.
void RagDoll::captureStartShape()
{
    Vec3 zero;
    setVec(zero, 0.0f, 0.0f, 0.0f);
    m_startShape.assign(m_particles.size(), zero);
    m_muscleAge = 0.0f;
    Vec3 right, up, forward, hips, shoulders;
    m_muscleOn = bodyFrame(right, up, forward, hips, shoulders);
    if (!m_muscleOn)
        return;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const int bone = m_template->m_particles[i].m_bone;
        if (!isHeldBone(bone))
            continue;
        const Vec3 d = vecSub(m_particles[i].m_position, isLegBone(bone) ? hips : shoulders);
        setVec(m_startShape[i], vecDot(d, right), vecDot(d, up), vecDot(d, forward));
    }
}

void RagDoll::endMuscle(const char* reason)
{
    if (!m_muscleOn)
        return;
    m_muscleOn = false;
    if (ragdoll_settings::enabled(ragdoll_settings::SW_MUSCLE))
        hfe::tempragdoll::line("muscle rd=%p off=%s age=%.2f headHit=%d", static_cast<void*>(this), reason,   // [TEMP]
                               m_muscleAge, m_headHit ? 1 : 0);
    std::strncpy(m_tempCorpse.muscle, reason, sizeof(m_tempCorpse.muscle) - 1);   // [TEMP]
}

// [CHOSEN, not recovered] A dying body does not go slack in one step: arms, head and (muscleLegShare)
// legs are pulled toward the shape they had at death, with a strength that falls to nothing over
// muscleTime. Only the shape is held, relative to the body, so the fall and the turn stay free. The
// limbs' speed relative to the body is taken away in the same share. Without a network trunk the whole
// body takes the opposite mean, so the centre of mass is not moved.
void RagDoll::applyMuscle(float step)
{
    if (!m_muscleOn || !ragdoll_settings::enabled(ragdoll_settings::SW_MUSCLE))
        return;
    if (hasPins())
    {
        endMuscle("pinned");
        return;
    }
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();
    if (m_muscleAge >= tune.muscleTime || m_startShape.size() != m_particles.size())
    {
        endMuscle("done");
        return;
    }
    const float strength = 1.0f - m_muscleAge / tune.muscleTime;
    m_muscleAge += step;
    Vec3 right, up, forward, hips, shoulders;
    if (!bodyFrame(right, up, forward, hips, shoulders))
        return;

    Vec3 zero, meanSpeed;
    setVec(zero, 0.0f, 0.0f, 0.0f);
    meanSpeed = zero;
    float mass = 0.0f;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const Particle& p = m_particles[i];
        meanSpeed = vecAdd(meanSpeed, vecScale(vecSub(p.m_position, p.m_oldPosition), p.m_mass));
        mass += p.m_mass;
    }
    if (mass <= 0.0f)
        return;
    meanSpeed = vecScale(meanSpeed, 1.0f / mass);

    const float pull = (1.0f - expf(-tune.muscleRate * step)) * strength;
    std::vector<Vec3> move(m_particles.size(), zero);
    std::vector<Vec3> change(m_particles.size(), zero);
    Vec3 meanMove = zero;
    Vec3 meanChange = zero;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const Particle& p = m_particles[i];
        const int bone = m_template->m_particles[i].m_bone;
        if (!isHeldBone(bone))
            continue;
        const float share = isLegBone(bone) ? pull * tune.muscleLegShare : pull;
        const Vec3& local = m_startShape[i];
        const Vec3 target = vecAdd(isLegBone(bone) ? hips : shoulders,
                                   vecAdd(vecScale(right, local.x),
                                          vecAdd(vecScale(up, local.y), vecScale(forward, local.z))));
        move[i] = vecScale(vecSub(target, p.m_position), share);
        change[i] = vecScale(vecSub(meanSpeed, vecSub(p.m_position, p.m_oldPosition)), share);
        meanMove = vecAdd(meanMove, vecScale(move[i], p.m_mass));
        meanChange = vecAdd(meanChange, vecScale(change[i], p.m_mass));
    }
    meanMove = vecScale(meanMove, 1.0f / mass);
    meanChange = vecScale(meanChange, 1.0f / mass);

    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        if (m_isClient && p.m_netControlled)
            continue;
        const Vec3 shift = m_isClient ? move[i] : vecSub(move[i], meanMove);
        const Vec3 speed = m_isClient ? change[i] : vecSub(change[i], meanChange);
        p.m_position = vecAdd(p.m_position, shift);
        p.m_oldPosition = vecAdd(p.m_oldPosition, vecSub(shift, speed));
        p.m_lastMove = vecAdd(p.m_lastMove, speed);
    }
}

// [CHOSEN, not recovered] The head-to-hip distances that the neck limit replaces. Without them the head
// keeps its two shoulder distances and can only nod about the shoulder line.
bool RagDoll::replacesDistance(int a, int b) const
{
    const int ba = m_template->findBoneIndex(a);
    const int bb = m_template->findBoneIndex(b);
    const bool headToHip = (ba == 47 && (bb == 1 || bb == 6)) || (bb == 47 && (ba == 1 || ba == 6));
    return headToHip && anatomyActive(ragdoll_settings::SW_NECK);
}

// [CHOSEN, not recovered] Range of the nod: neckForward toward the chest, neckBack the other way, from
// head in line with the body. Sideways tilt and turning do not exist in these particles.
void RagDoll::checkNeckLimit()
{
    if (!anatomyActive(ragdoll_settings::SW_NECK))
        return;
    Vec3 right, up, forward, hips, shoulders;
    if (!bodyFrame(right, up, forward, hips, shoulders))
        return;
    Particle& head = m_particles[m_template->findParticleIndex(47)];
    const Particle& shoulderA = m_particles[m_template->findParticleIndex(15)];
    const Particle& shoulderB = m_particles[m_template->findParticleIndex(31)];
    Vec3 axis = vecSub(shoulderA.m_position, shoulderB.m_position);
    const float width = vecLength(axis);
    if (width <= 1e-4f)
        return;
    axis = vecScale(axis, 1.0f / width);
    Vec3 straight = vecSub(shoulders, hips);
    straight = vecSub(straight, vecScale(axis, vecDot(straight, axis)));
    const float height = vecLength(straight);
    if (height <= 1e-4f)
        return;
    straight = vecScale(straight, 1.0f / height);
    const Vec3 ahead = vecCross(straight, axis);

    const Vec3 neck = vecSub(head.m_position, shoulders);
    const float along = vecDot(neck, straight);
    const float front = vecDot(neck, ahead);
    const float radius = sqrtf(along * along + front * front);
    if (radius <= 1e-4f)
        return;
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();
    const float pitch = atan2f(front, along) / kDegToRad;
    float allowed = pitch;
    if (allowed > tune.neckForward)
        allowed = tune.neckForward;
    else if (allowed < -tune.neckBack)
        allowed = -tune.neckBack;
    if (fabsf(allowed - pitch) < 1e-3f)
        return;
    const Vec3 target = vecAdd(vecScale(axis, vecDot(neck, axis)),
                               vecAdd(vecScale(straight, radius * cosf(allowed * kDegToRad)),
                                      vecScale(ahead, radius * sinf(allowed * kDegToRad))));
    limitAgainstTrunk(head, vecLength(vecSub(head.m_position, shoulderA.m_position)), vecSub(target, neck),
                      tune.neckStiffness, tune.neckRate);
}

// [TEMP] [RETIRE-WHEN: ragdoll-step1-verified] The corpse summary. Reads the body, changes nothing in it.
void RagDoll::tempCorpseReset()
{
    static unsigned int nextId = 0;
    m_tempCorpse = TempCorpse();
    m_tempLast.clear();
    if (!hfe::tempragdoll::enabled())
        return;
    TempCorpse& c = m_tempCorpse;
    c.id = ++nextId;
    c.hitBone = -1;
    c.low = c.contact = c.sleep = -1.0f;
    c.nextAt = 1.0f / 30.0f;
    std::strcpy(c.cause, "none");
    std::strcpy(c.weapon, "-");
    std::strcpy(c.muscle, "-");
    std::strcpy(c.lastWake, "-");
    std::strcpy(c.forceKind, "-");
    std::strcpy(c.vehicle, "-");
    c.firstAge = c.lastNetAt = c.handover = c.lastWakeAt = c.forceAge = c.seatSkipLastAt = -1.0f;
    c.forceBone = c.attacker = c.damageType = c.hitMaterial = c.groundMaterial = -1;
    Vec3 centre;
    setVec(centre, 0.0f, 0.0f, 0.0f);
    float mass = 0.0f;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        centre = vecAdd(centre, vecScale(m_particles[i].m_position, m_particles[i].m_mass));
        mass += m_particles[i].m_mass;
    }
    if (mass > 0.0f)
    {
        c.start[0] = centre.x / mass;
        c.start[1] = centre.y / mass;
        c.start[2] = centre.z / mass;
        c.started = true;
        for (size_t i = 0; i < m_particles.size(); ++i)
            m_tempLast.push_back(m_particles[i].m_position);
        for (int k = 0; k < 3; ++k)
            c.stepLast[k] = c.start[k];
    }
}

// The mass centre of the body.
Vec3 RagDoll::tempMassCentre() const
{
    Vec3 centre;
    setVec(centre, 0.0f, 0.0f, 0.0f);
    float mass = 0.0f;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        centre = vecAdd(centre, vecScale(m_particles[i].m_position, m_particles[i].m_mass));
        mass += m_particles[i].m_mass;
    }
    return mass > 0.0f ? vecScale(centre, 1.0f / mass) : centre;
}

// A joined client's body starts where the client last saw the soldier; the first network state moves
// it. Measure the motion from there, so the jump is not counted as launch, travel or limb speed. The
// jump itself stays in firstOffset / firstWorst.
void RagDoll::tempCorpseRestart()
{
    TempCorpse& c = m_tempCorpse;
    if (!c.started || c.done || m_tempLast.size() != m_particles.size())
        return;
    const Vec3 centre = tempMassCentre();
    c.start[0] = c.stepLast[0] = centre.x;
    c.start[1] = c.stepLast[1] = centre.y;
    c.start[2] = c.stepLast[2] = centre.z;
    for (size_t i = 0; i < m_particles.size(); ++i)
        m_tempLast[i] = m_particles[i].m_position;
    c.lastAt = m_tempLogAge;
    c.launch = c.launchSide = c.rise = c.travel = c.travelMax = 0.0f;
    c.limbPeakEarly = c.limbPeakLate = 0.0f;
    c.tooFast = 0;
    c.steps = 0;
    c.firstAge = m_tempLogAge;
    c.stale = c.firstOffset > 3.0f ? 1 : 0;
}

// Mass centre speed of each of the first ten steps after death (or after the first network state).
void RagDoll::tempStepSample(float step)
{
    TempCorpse& c = m_tempCorpse;
    if (!c.started || c.done || step <= 0.0f)
        return;
    const Vec3 centre = tempMassCentre();
    if (c.steps < 10)
    {
        const float dx = centre.x - c.stepLast[0], dy = centre.y - c.stepLast[1], dz = centre.z - c.stepLast[2];
        c.stepV[c.steps] = sqrtf(dx * dx + dy * dy + dz * dz) / step;
        c.stepVy[c.steps] = dy / step;
        ++c.steps;
    }
    c.stepLast[0] = centre.x;
    c.stepLast[1] = centre.y;
    c.stepLast[2] = centre.z;
}

// One network state: the gap since the last one and, after the first, the largest particle error.
void RagDoll::tempNetState(float error, bool first)
{
    TempCorpse& c = m_tempCorpse;
    if (!c.started || c.done)
        return;
    ++c.netStates;
    if (c.lastNetAt >= 0.0f)
    {
        const float gap = m_tempLogAge - c.lastNetAt;
        c.netGapSum += gap;
        if (gap > c.netGapMax)
            c.netGapMax = gap;
    }
    c.lastNetAt = m_tempLogAge;
    if (first)
        tempCorpseRestart();
    else if (error > c.netErrMax)
        c.netErrMax = error;
}

void RagDoll::tempWake(const char* reason)
{
    TempCorpse& c = m_tempCorpse;
    if (!c.started || c.done)
        return;
    if (reason[0] == 'm')
        ++c.wakeMove;
    else
        ++c.wakeObject;
    c.lastWakeAt = m_tempLogAge;
    std::strncpy(c.lastWake, reason, sizeof(c.lastWake) - 1);
    c.lastWake[sizeof(c.lastWake) - 1] = '\0';
}

// Names the cause from what the soldier knows at death. The order matters: a blast or a vehicle can
// leave an older bullet record behind. The raw values are logged too, so a script can judge again.
void RagDoll::tempLogDeath(const char* weapon, int hitBone, const Vec3& hitDirection, const Vec3& blast,
                           bool runOver, bool inVehicle, const Vec3& velocity, const TempDeathExtra& extra)
{
    TempCorpse& c = m_tempCorpse;
    if (!c.started)
        return;
    c.soldier = extra.soldier;
    c.attacker = extra.attacker;
    c.damageType = extra.damageType;
    c.hitMaterial = extra.hitMaterial;
    c.groundMaterial = extra.groundMaterial;
    c.hitPlace = extra.hitPlace;
    c.collisionHeight = extra.collisionHeight;
    c.hitPoints = extra.hitPoints;
    c.water = extra.water;
    c.blastOnce = extra.blastOnce;
    c.blastRemoved = extra.blastRemoved;
    c.seatExit = extra.seatExit;
    if (extra.vehicle && *extra.vehicle)
    {
        std::strncpy(c.vehicle, extra.vehicle, sizeof(c.vehicle) - 1);
        c.vehicle[sizeof(c.vehicle) - 1] = '\0';
    }
    c.blast = vecLength(blast);
    c.hitBone = hitBone;
    c.hitDir[0] = hitDirection.x;
    c.hitDir[1] = hitDirection.y;
    c.hitDir[2] = hitDirection.z;
    c.death[0] = velocity.x;
    c.death[1] = velocity.y;
    c.death[2] = velocity.z;
    if (weapon && *weapon)
    {
        std::strncpy(c.weapon, weapon, sizeof(c.weapon) - 1);
        c.weapon[sizeof(c.weapon) - 1] = '\0';
    }
    const char* cause = "other";
    if (runOver)
        cause = "runover";
    else if (inVehicle)
        cause = "invehicle";
    else if (c.blast > 0.0f)
        cause = "explosion";
    else if (velocity.y < -9.0f)
        cause = "fall";
    else if (hitBone >= 0 && hitBone != 255 && vecDot(hitDirection, hitDirection) > 0.0f)
        cause = "bullet";
    std::strcpy(c.cause, cause);
}

// Once per 1/30 s of the body's own time.
void RagDoll::tempCorpseSample()
{
    TempCorpse& c = m_tempCorpse;
    if (!c.started || c.done || m_tempLogAge + 1e-4f < c.nextAt || m_tempLast.size() != m_particles.size())
        return;
    const float age = m_tempLogAge;
    const float window = age - c.lastAt;
    c.lastAt = age;
    c.nextAt = age + 1.0f / 30.0f;
    if (window <= 0.0f)
        return;

    Vec3 centre, before;
    setVec(centre, 0.0f, 0.0f, 0.0f);
    before = centre;
    float mass = 0.0f;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        centre = vecAdd(centre, vecScale(m_particles[i].m_position, m_particles[i].m_mass));
        before = vecAdd(before, vecScale(m_tempLast[i], m_particles[i].m_mass));
        mass += m_particles[i].m_mass;
    }
    if (mass <= 0.0f)
        return;
    centre = vecScale(centre, 1.0f / mass);
    before = vecScale(before, 1.0f / mass);
    const Vec3 moved = vecSub(centre, before);
    const float speed = vecLength(moved) / window;

    float sum = 0.0f, peak = 0.0f;
    int limbs = 0;
    bool broken = speed != speed;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const Particle& p = m_particles[i];
        const Vec3 own = vecSub(p.m_position, m_tempLast[i]);
        if (vecLength(own) / window > 80.0f)
            ++c.tooFast;
        broken = broken || own.x != own.x || own.y != own.y || own.z != own.z;
        const int b = p.m_bone;
        if (b == 1 || b == 6 || b == 15 || b == 31)
            continue;
        const float relative = vecLength(vecSub(own, moved)) / window;
        sum += relative * relative;
        ++limbs;
        if (relative > peak)
            peak = relative;
    }
    if (broken)
        ++c.notANumber;
    if (age <= 0.5f)
    {
        if (peak > c.limbPeakEarly)
            c.limbPeakEarly = peak;
        if (speed > c.launch)
            c.launch = speed;
        const float side = sqrtf(moved.x * moved.x + moved.z * moved.z) / window;
        if (side > c.launchSide)
            c.launchSide = side;
    }
    else if (age <= 2.0f && peak > c.limbPeakLate)
        c.limbPeakLate = peak;
    if (speed > 0.1f || (limbs && sqrtf(sum / static_cast<float>(limbs)) > 0.1f))
        c.still = age;
    if (centre.y - c.start[1] > c.rise)
        c.rise = centre.y - c.start[1];
    const float dx = centre.x - c.start[0], dz = centre.z - c.start[2];
    c.travel = sqrtf(dx * dx + dz * dz);
    if (c.travel > c.travelMax)
        c.travelMax = c.travel;
    if (c.contact < 0.0f && m_settled)
        c.contact = age;
    if (m_updateMode > c.maxMode)
        c.maxMode = m_updateMode;
    if (hasPins())
        c.pinned = 1;

    Vec3 right, up, forward, hips, shoulders;
    if (bodyFrame(right, up, forward, hips, shoulders))
    {
        // Fixed angles, the same with every switch, so that settings can be compared.
        ++c.samples;
        for (int leg = 0; leg < 2; ++leg)                   // [TEMP] knee past straight
        {
            const float flexNow = signedKneeFlex(leg);
            if (-flexNow > m_tempHyperMax[leg])
            {
                m_tempHyperMax[leg] = -flexNow;
                m_tempHyperAt[leg] = age;
            }
            if (-flexNow > 5.0f)
                ++m_tempHyper5[leg];
            if (age >= 2.0f && m_tempKnee2[leg] == -999.0f)
                m_tempKnee2[leg] = flexNow;
        }
        const float degrees = 1.0f / kDegToRad;
        static const int legs[2][3] = { { 1, 2, 4 }, { 6, 7, 9 } };
        float lowestAnkle = 1e30f;
        for (int side = 0; side < 2; ++side)
        {
            const Vec3 hip = m_particles[m_template->findParticleIndex(legs[side][0])].m_position;
            const Vec3 knee = m_particles[m_template->findParticleIndex(legs[side][1])].m_position;
            const Vec3 ankle = m_particles[m_template->findParticleIndex(legs[side][2])].m_position;
            if (ankle.y < lowestAnkle)
                lowestAnkle = ankle.y;
            Vec3 thigh = vecSub(knee, hip), shin = vecSub(ankle, knee);
            const float lt = vecLength(thigh), ls = vecLength(shin);
            if (lt <= 1e-4f || ls <= 1e-4f)
                continue;
            thigh = vecScale(thigh, 1.0f / lt);
            shin = vecScale(shin, 1.0f / ls);
            const Vec3 bend = vecCross(right, thigh);
            const float lb = vecLength(bend);
            if (lb > 0.2f && vecDot(shin, bend) / lb > 0.17f)
                ++c.kneeWrong;
            if (acosf(clampf(-vecDot(thigh, shin), -1.0f, 1.0f)) * degrees < 35.0f)
                ++c.kneeFold;
            const float down = -vecDot(thigh, up), ahead = vecDot(thigh, forward);
            const float spread = asinf(clampf(vecDot(thigh, right) * (side == 0 ? 1.0f : -1.0f), -1.0f, 1.0f)) * degrees;
            const float flex = atan2f(ahead, down) * degrees;
            if (spread > 55.0f || spread < -40.0f
                || (sqrtf(down * down + ahead * ahead) > 0.3f && (flex > 133.0f || flex < -33.0f)))
                ++c.hipOut;
        }
        static const int arms[2][3] = { { 15, 16, 19 }, { 31, 32, 34 } };
        for (int side = 0; side < 2; ++side)
        {
            const Vec3 elbow = m_particles[m_template->findParticleIndex(arms[side][1])].m_position;
            const Vec3 a = vecSub(m_particles[m_template->findParticleIndex(arms[side][0])].m_position, elbow);
            const Vec3 b = vecSub(m_particles[m_template->findParticleIndex(arms[side][2])].m_position, elbow);
            const float length = vecLength(a) * vecLength(b);
            if (length > 1e-6f && acosf(clampf(vecDot(a, b) / length, -1.0f, 1.0f)) * degrees < 32.0f)
                ++c.elbowFold;
        }
        const Vec3 head = vecSub(m_particles[m_template->findParticleIndex(47)].m_position, shoulders);
        const float pitch = atan2f(vecDot(head, forward), vecDot(head, up)) * degrees;
        if (pitch > 55.0f || pitch < -45.0f)
            ++c.neckOut;
        if (c.low < 0.0f && shoulders.y - lowestAnkle < 0.5f)
            c.low = age;
    }

    // Through the ground: terrain between a point high above a particle and the particle, every third
    // window. Buildings and objects are not terrain and are not checked.
    if (hfe::world::heightmapCluster && c.samples % 3 == 0)
    {
        hfe::world::IHeightmapCluster* const cluster =
            reinterpret_cast<hfe::world::IHeightmapCluster*>(hfe::world::heightmapCluster);
        ++c.groundChecks;
        bool under = false;
        for (size_t i = 0; i < m_particles.size(); ++i)
        {
            const Vec3 at = m_particles[i].m_position;
            Vec3 above = at;
            above.y += 50.0f;
            Vec3 hitPoint, normal;
            float fraction = 0.0f;
            unsigned char material = 0;
            if (cluster->intersectRayInWorldCoords(above, at, hitPoint, fraction, normal, material, true)
                && material != 1 && normal.y > 0.0f && hitPoint.y - at.y > 0.15f)
            {
                under = true;
                if (hitPoint.y - at.y > c.depth)
                    c.depth = hitPoint.y - at.y;
            }
        }
        if (under)
            ++c.underGround;
    }

    for (size_t i = 0; i < m_particles.size(); ++i)
        m_tempLast[i] = m_particles[i].m_position;
    if (age >= 10.0f)
        tempCorpseEnd("age10");
}

// [TEMP] The legs as the body ends. facing: the chest's up component (1 = on its back, -1 = on its
// face). Per leg: knee bend, knee sideways angle, thigh forward, thigh outward (degrees) and the
// ankle's height above the terrain (m; -1000 = no terrain found, objects are not checked).
void RagDoll::tempLogPose()
{
    Vec3 right, up, forward, hips, shoulders;
    if (!bodyFrame(right, up, forward, hips, shoulders))
        return;
    const float degrees = 1.0f / kDegToRad;
    static const int legs[2][3] = { { 1, 2, 4 }, { 6, 7, 9 } };
    float flex[2] = { 0.0f, 0.0f }, side[2] = { 0.0f, 0.0f }, thighForward[2] = { 0.0f, 0.0f };
    float spread[2] = { 0.0f, 0.0f }, foot[2] = { -1000.0f, -1000.0f };
    for (int i = 0; i < 2; ++i)
    {
        const int h = m_template->findParticleIndex(legs[i][0]);
        const int k = m_template->findParticleIndex(legs[i][1]);
        const int a = m_template->findParticleIndex(legs[i][2]);
        if (h < 0 || k < 0 || a < 0)
            return;
        const Vec3 ankle = m_particles[a].m_position;
        Vec3 thigh = vecSub(m_particles[k].m_position, m_particles[h].m_position);
        Vec3 shin = vecSub(ankle, m_particles[k].m_position);
        const float lt = vecLength(thigh), ls = vecLength(shin);
        if (lt <= 1e-4f || ls <= 1e-4f)
            return;
        thigh = vecScale(thigh, 1.0f / lt);
        shin = vecScale(shin, 1.0f / ls);
        flex[i] = acosf(clampf(vecDot(thigh, shin), -1.0f, 1.0f)) * degrees;
        Vec3 bend = vecCross(right, thigh);
        const float lb = vecLength(bend);
        if (lb > 0.2f)
        {
            Vec3 axis = vecCross(vecScale(bend, 1.0f / lb), thigh);
            normalizeShipped(axis);
            side[i] = asinf(clampf(vecDot(shin, axis), -1.0f, 1.0f)) * degrees;
        }
        thighForward[i] = atan2f(vecDot(thigh, forward), -vecDot(thigh, up)) * degrees;
        spread[i] = asinf(clampf(vecDot(thigh, right) * (i == 0 ? 1.0f : -1.0f), -1.0f, 1.0f)) * degrees;
        if (hfe::world::heightmapCluster)
        {
            Vec3 above = ankle, below = ankle;
            above.y += 2.0f;
            below.y -= 10.0f;
            Vec3 hit, normal;
            float fraction = 0.0f;
            unsigned char material = 0;
            if (reinterpret_cast<hfe::world::IHeightmapCluster*>(hfe::world::heightmapCluster)
                    ->intersectRayInWorldCoords(above, below, hit, fraction, normal, material, true))
                foot[i] = ankle.y - hit.y;
        }
    }
    hfe::tempragdoll::line(
        "pose id=%u rd=%p facing=%.2f kneeL=%.0f sideL=%.0f hipL=%.0f outL=%.0f footL=%.2f "
        "kneeR=%.0f sideR=%.0f hipR=%.0f outR=%.0f footR=%.2f",
        m_tempCorpse.id, static_cast<void*>(this), forward.y, flex[0], side[0], thighForward[0], spread[0],
        foot[0], flex[1], side[1], thighForward[1], spread[1], foot[1]);
}

// [TEMP] [RETIRE-WHEN: ragdoll-step1-verified] The knee as checkKneeHinges measures it: seen along
// right x thigh, the ankle goes back. Negative = past straight (hyperextension).
float RagDoll::signedKneeFlex(int side)
{
    const int hipBone = side == 0 ? 1 : 6;
    const Particle& hip = m_particles[m_template->findParticleIndex(hipBone)];
    const Particle& knee = m_particles[m_template->findParticleIndex(hipBone + 1)];
    const Particle& ankle = m_particles[m_template->findParticleIndex(hipBone + 3)];
    Vec3 thigh = vecSub(knee.m_position, hip.m_position);
    Vec3 shin = vecSub(ankle.m_position, knee.m_position);
    const float lt = vecLength(thigh), ls = vecLength(shin);
    if (lt <= 1e-4f || ls <= 1e-4f)
        return 0.0f;
    thigh = vecScale(thigh, 1.0f / lt);
    shin = vecScale(shin, 1.0f / ls);
    Vec3 axis = vecCross(getRight(), thigh);
    if (vecLength(axis) < 0.2f)
        return 0.0f;
    normalizeShipped(axis);
    return atan2f(-vecDot(shin, axis), vecDot(shin, thigh)) / kDegToRad;
}

// Writes the line once: at sleep, after 10 s, or when the body is deleted before that.
void RagDoll::tempCorpseEnd(const char* end)
{
    TempCorpse& c = m_tempCorpse;
    if (!c.started || c.done)
        return;
    c.done = true;
    tempLogPose();
    hfe::tempragdoll::line("kneeflex id=%u rd=%p kneeL=%.0f kneeR=%.0f at2sL=%.0f at2sR=%.0f hyperL=%.1f hyperR=%.1f "   // [TEMP]
                           "hyperLAt=%.2f hyperRAt=%.2f over5L=%d over5R=%d samples=%d",                           // [TEMP]
                           c.id, static_cast<void*>(this), signedKneeFlex(0), signedKneeFlex(1),   // [TEMP]
                           m_tempKnee2[0], m_tempKnee2[1], m_tempHyperMax[0], m_tempHyperMax[1],   // [TEMP]
                           m_tempHyperAt[0], m_tempHyperAt[1], m_tempHyper5[0], m_tempHyper5[1], c.samples);   // [TEMP]
    hfe::tempragdoll::line("limits id=%u rd=%p armSwing=%d armTwist=%d twistMax=%.0f legCalm=%d legCalmMax=%.2f",   // [TEMP]
                           c.id, static_cast<void*>(this), m_tempArmSwing, m_tempArmTwist, m_tempArmTwistMax,   // [TEMP]
                           m_tempLegCalm, m_tempLegCalmMax);      // [TEMP]
    const float step = ragdollBaseStep();
    hfe::tempragdoll::line(
        "corpse id=%u rd=%p side=%s end=%s age=%.2f tickHz=%.0f step=%.6f switches=%05x fromServer=%d mode=%d "
        "cause=%s weapon=%s hitBone=%d hitDir=%.2f,%.2f,%.2f blast=%.1f deathVel=%.2f,%.2f,%.2f pos=%.1f,%.1f,%.1f "
        "launch=%.2f launchSide=%.2f rise=%.2f travel=%.2f travelMax=%.2f limbPeak05=%.2f limbPeak2=%.2f "
        "contact=%.2f low=%.2f still=%.2f sleep=%.2f samples=%d kneeWrong=%d kneeFold=%d hipOut=%d elbowFold=%d "
        "neckOut=%d groundChecks=%d underGround=%d depth=%.2f tooFast=%d nan=%d pinned=%d muscle=%s "
        "firstOffset=%.3f firstWorst=%.3f",
        c.id, static_cast<void*>(this), c.fromNet || m_isClient ? "client" : "server", end, m_tempLogAge,
        1.0 / hfe::tickrate::tickSeconds(), step, ragdoll_settings::enabledMask(),
        ragdoll_settings::hasServerMask() ? 1 : 0, c.maxMode, c.cause, c.weapon, c.hitBone, c.hitDir[0], c.hitDir[1],
        c.hitDir[2], c.blast, c.death[0], c.death[1], c.death[2], c.start[0], c.start[1], c.start[2], c.launch,
        c.launchSide, c.rise, c.travel, c.travelMax, c.limbPeakEarly, c.limbPeakLate, c.contact, c.low, c.still,
        c.sleep, c.samples, c.kneeWrong, c.kneeFold, c.hipOut, c.elbowFold, c.neckOut, c.groundChecks,
        c.underGround, c.depth, c.tooFast, c.notANumber, c.pinned, c.muscle, c.firstOffset, c.firstWorst);
    hfe::tempragdoll::line(
        "corpsex id=%u rd=%p soldier=%p attacker=%d damageType=%d vehicle=%s hitPlace=%.2f collisionHeight=%.2f "
        "hitPoints=%.1f water=%.2f hitMaterial=%d groundMaterial=%d force=%s forceBone=%d forceLen=%.1f "
        "forceAge=%.3f forceSteps=%d stepV=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f "
        "stepVy=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f steps=%d firstAge=%.3f stale=%d netStates=%d "
        "netGapMean=%.3f netGapMax=%.3f netErrMax=%.3f handover=%.2f wakeMove=%d wakeObject=%d lastWake=%s "
        "lastWakeAt=%.2f blastOnce=%d blastRemoved=%.2f seatExit=%.2f seatSkips=%d seatSkipLastAt=%.2f "
        "far20=%d under=%d headHit=%d",
        c.id, static_cast<void*>(this), c.soldier, c.attacker, c.damageType, c.vehicle, c.hitPlace,
        c.collisionHeight, c.hitPoints, c.water, c.hitMaterial, c.groundMaterial, c.forceKind, c.forceBone,
        c.forceLen, c.forceAge, c.forceSteps, c.stepV[0], c.stepV[1], c.stepV[2], c.stepV[3], c.stepV[4],
        c.stepV[5], c.stepV[6], c.stepV[7], c.stepV[8], c.stepV[9], c.stepVy[0], c.stepVy[1], c.stepVy[2],
        c.stepVy[3], c.stepVy[4], c.stepVy[5], c.stepVy[6], c.stepVy[7], c.stepVy[8], c.stepVy[9], c.steps,
        c.firstAge, c.stale, c.netStates, c.netStates > 1 ? c.netGapSum / static_cast<float>(c.netStates - 1) : 0.0f,
        c.netGapMax, c.netErrMax, c.handover, c.wakeMove, c.wakeObject, c.lastWake, c.lastWakeAt,
        c.blastOnce, c.blastRemoved, c.seatExit, c.seatSkips, c.seatSkipLastAt, c.travelMax > 20.0f ? 1 : 0,
        c.underGround > 0 ? 1 : 0, m_headHit ? 1 : 0);
}

void RagDoll::applyContact(Particle& p, const Vec3& normal)
{
    const size_t index = static_cast<size_t>(&p - &m_particles[0]);
    if (index < 32)
        m_touching |= 1u << index;
    if (!ragdoll_settings::enabled(ragdoll_settings::SW_CONTACT_FRICTION) || hasPins())
        return;
    const float into = vecDot(p.m_lastMove, normal);
    const Vec3 along = vecSub(p.m_lastMove, vecScale(normal, into));
    p.m_lastMove = vecAdd(vecScale(along, 1.0f - ragdoll_settings::tuning().contactFriction),
                          vecScale(normal, into > 0.0f ? into : 0.0f));
}

// [CHOSEN, not recovered] SW_SETTLE. Limits and the ground keep correcting a lying body, which can
// show as shaking. After a second, a body that lies on at least three points and moves slowly loses
// its speed.
void RagDoll::applySettle(float step)
{
    const float rate = ragdoll_settings::tuning().settleRate;
    if (rate <= 0.0f || !ragdoll_settings::enabled(ragdoll_settings::SW_SETTLE) || hasPins()
        || m_age < 1.0f || step <= 0.0f)
        return;
    int touching = 0;
    for (unsigned int bits = m_touching; bits; bits &= bits - 1)
        ++touching;
    if (touching < 3)
        return;
    const float limit = 1.5f * step;                         // 1.5 m/s as a displacement per step
    for (size_t i = 0; i < m_particles.size(); ++i)
        if (vecLength(vecSub(m_particles[i].m_position, m_particles[i].m_oldPosition)) > limit)
            return;
    const float k = 1.0f - expf(-rate * step);
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        if (m_isClient && p.m_netControlled)
            continue;
        p.m_oldPosition = vecAdd(p.m_oldPosition, vecScale(vecSub(p.m_position, p.m_oldPosition), k));
        p.m_lastMove = vecScale(p.m_lastMove, 1.0f - k);
    }
}

// [CHOSEN, not recovered] SW_LEG_CALM. Hip limits and the ground correct a lying leg from both sides,
// and the leg can leave with the sum: it "pops up". While the trunk lies and the body touches the
// ground, a knee or ankle may rise only a little faster than its hip. A body in the air is not touched,
// so blasts and falls move the legs as before.
void RagDoll::applyLegCalm(float step)
{
    if (!ragdoll_settings::enabled(ragdoll_settings::SW_LEG_CALM) || hasPins() || step <= 0.0f)
        return;
    int touching = 0;
    for (unsigned int bits = m_touching; bits; bits &= bits - 1)
        ++touching;
    Vec3 right, up, forward, hipCentre, shoulders;
    if (touching < 2 || !bodyFrame(right, up, forward, hipCentre, shoulders) || fabsf(up.y) > 0.7f)
        return;
    const float limit = ragdoll_settings::tuning().legCalmSpeed * step;
    static const int hips[2] = { 1, 6 };
    for (int side = 0; side < 2; ++side)
    {
        const Particle& hip = m_particles[m_template->findParticleIndex(hips[side])];
        const float hipRise = hip.m_position.y - hip.m_oldPosition.y;
        static const int legBone[2] = { 1, 3 };          // knee and ankle: hip + 1 and hip + 3
        for (int j = 0; j < 2; ++j)
        {
            Particle& p = m_particles[m_template->findParticleIndex(hips[side] + legBone[j])];
            const float excess = p.m_position.y - p.m_oldPosition.y - hipRise - limit;
            if (excess <= 0.0f)
                continue;
            p.m_oldPosition.y += excess;
            p.m_lastMove.y -= excess;
            ++m_tempLegCalm;                                      // [TEMP]
            if (excess / step > m_tempLegCalmMax)                 // [TEMP]
                m_tempLegCalmMax = excess / step;                 // [TEMP]
        }
    }
}

// Multiplies every stored per-step displacement.
void RagDoll::rescaleSpeeds(float factor)
{
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        p.m_oldPosition = vecSub(p.m_position, vecScale(vecSub(p.m_position, p.m_oldPosition), factor));
        p.m_lastMove = vecScale(p.m_lastMove, factor);
    }
}


// [CHOSEN, not recovered] SW_POSE_FIT. The death animation does not obey the ragdoll's joint lengths
// and limits, and a lying pose is partly inside the ground. Solved in the first step, those errors
// become speed: the ground takes the downward part and keeps the rest, so a lying body was thrown up
// as if it stood up. Here the pose is solved first and every particle keeps the speed it had before.
void RagDoll::fitStartPose()
{
    if (hasPins() || m_particles.empty())
        return;
    std::vector<Vec3> speed(m_particles.size());
    std::vector<Vec3> lastMove(m_particles.size());
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        speed[i] = vecSub(p.m_position, p.m_oldPosition);
        lastMove[i] = p.m_lastMove;
    }
    std::vector<Vec3> tempStart(m_particles.size());             // [TEMP]
    for (size_t i = 0; i < m_particles.size(); ++i)               // [TEMP]
        tempStart[i] = m_particles[i].m_position;                 // [TEMP]
    const bool settled = m_settled;
    const bool hadCollision = m_hasCollision;
    const ParticleCollision collision = m_particleCollision;
    for (int pass = 0; pass < 8; ++pass)           // the limits are rate capped, so several passes
    {
        for (size_t i = 0; i < m_particles.size(); ++i)
        {
            m_particles[i].m_oldPosition = m_particles[i].m_position;
            setVec(m_particles[i].m_lastMove, 0.0f, 0.0f, 0.0f);
        }
        satisfyConstraints();
    }
    float tempShift = 0.0f, tempUp = 0.0f;                        // [TEMP]
    for (size_t i = 0; i < m_particles.size(); ++i)               // [TEMP]
    {                                                             // [TEMP]
        const Vec3 moved = vecSub(m_particles[i].m_position, tempStart[i]);   // [TEMP]
        tempShift = vecLength(moved) > tempShift ? vecLength(moved) : tempShift;   // [TEMP]
        tempUp = moved.y > tempUp ? moved.y : tempUp;             // [TEMP]
    }                                                             // [TEMP]
    hfe::tempragdoll::line("posefit rd=%p shift=%.3f up=%.3f", static_cast<void*>(this),   // [TEMP]
                           tempShift, tempUp);                    // [TEMP]
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        p.m_oldPosition = vecSub(p.m_position, speed[i]);
        p.m_lastMove = lastMove[i];
    }
    m_settled = settled;
    m_hasCollision = hadCollision;
    m_particleCollision = collision;
    // The muscle holds the fitted shape, not the animation's. A head hit or blast has ended it already.
    const bool muscleOn = m_muscleOn;
    captureStartShape();
    m_muscleOn = m_muscleOn && muscleOn;
}

// Runs constraint and collision iterations, restoring client-controlled particle positions after each round.
// Collects colliding objects once and releases them after the solve.

void RagDoll::satisfyConstraints()
{
    std::vector<Vec3> netPositions;
    if (m_isClient)
    {
        for (size_t i = 0; i < m_particles.size(); ++i)
            if (m_particles[i].m_netControlled)
                netPositions.push_back(m_particles[i].m_position);
    }

    if (*rd_useObjectCollision || *rd_useCapsuleCollision)
        getCollidingObjects();

    for (int round = 0; round < *rd_iterations; ++round)
    {
        if (*rd_useConstraints)
        {
            checkAngularConstraints();
            checkDihedralAngleConstraints();
            checkHipLimits();                               // [CHOSEN, not recovered] step 2
            checkNeckLimit();                               // [CHOSEN, not recovered] step 3
            checkKneeHinges();                              // [CHOSEN, not recovered] step 2
            checkLegAngularConstraints();
            checkDistanceLessThanConstraints();
            checkElbowLimits();                             // [CHOSEN, not recovered] step 2
            checkShoulderLimits();                          // [CHOSEN, not recovered]
            checkArmTorso();                                // [CHOSEN, not recovered]
            checkDistanceConstraints();
            // [CHOSEN, not recovered] The limits and the distance constraints pull against each
            // other; extra passes without the (costly) collision let them agree.
            if (anatomyActive(ragdoll_settings::SW_HIP_LIMITS) || anatomyActive(ragdoll_settings::SW_KNEE_HINGE)
                || anatomyActive(ragdoll_settings::SW_ELBOW_LIMIT) || anatomyActive(ragdoll_settings::SW_NECK)
                || anatomyActive(ragdoll_settings::SW_SHOULDER_LIMITS) || ragdoll_settings::tuning().armTorsoWidth > 0.0f)
            {
                for (int pass = 0; pass < ragdoll_settings::tuning().limitPasses; ++pass)
                {
                    checkHipLimits();
                    checkNeckLimit();
                    checkKneeHinges();
                    checkElbowLimits();
                    checkShoulderLimits();
                    checkArmTorso();
                    checkDistanceLessThanConstraints();
                    checkDistanceConstraints();
                }
            }
        }
        checkCollisionConstraints();

        if (m_isClient)
        {
            size_t k = 0;
            for (size_t i = 0; i < m_particles.size(); ++i)
            {
                Particle& p = m_particles[i];
                if (p.m_netControlled)
                {
                    p.m_position = netPositions[k];
                    p.m_oldPosition = netPositions[k];
                    ++k;
                }
            }
        }

        applyPins();
    }

    restoreCollidingObjects();
}


// The three body axes, from the two hips (1, 6) and the right shoulder (31):
// right   = normalise(hip1 - hip6)
// forward = normalise((hip6 - shoulder31) x (shoulder31 - hip1))
// up      = normalise(right x forward)

Vec3 RagDoll::getForward()
{
    const Particle& s = m_particles[m_template->findParticleIndex(31)];
    const Particle& h1 = m_particles[m_template->findParticleIndex(1)];
    const Particle& h6 = m_particles[m_template->findParticleIndex(6)];

#if DEDICATED && !defined(_MSC_VER)
    // ELF 08345F2D..08346037: live differences/cross products and live norm.
    using namespace hfe::world::response_arithmetic;
    const Vector w=difference(s.m_position,h1.m_position),u=difference(h6.m_position,s.m_position);
    const Vector cross{sub(mul(u.y,w.z),mul(u.z,w.y)),sub(mul(u.z,w.x),mul(w.z,u.x)),
        sub(mul(u.x,w.y),mul(u.y,w.x))};
    Vec3 forward=stored(cross);
    const Real length=add(mul(cross.z,cross.z),add(mul(cross.y,cross.y),mul(cross.x,cross.x)));
    if (!less(wide(std::fabs(store(sub(length,wide(1))))),wide(FLT_EPSILON))) {
        if (less(bf2x87::abs(length),wide(FLT_EPSILON))) forward={0,0,0};
        else forward=stored(times(load(forward),div(wide(1),root(length))));
    }
    return forward;
#else
    const float wx = s.m_position.x - h1.m_position.x;
    const float wy = s.m_position.y - h1.m_position.y;
    const float wz = s.m_position.z - h1.m_position.z;
    const float uy = h6.m_position.y - s.m_position.y;
    const float uz = h6.m_position.z - s.m_position.z;
    const float ux = h6.m_position.x - s.m_position.x;

    Vec3 forward;
    forward.x = uy * wz - uz * wy;
    forward.y = uz * wx - ux * wz;
    forward.z = ux * wy - uy * wx;
    normalizeShipped(forward);
    return forward;
#endif
}

Vec3 RagDoll::getRight()
{
    const Particle& h1 = m_particles[m_template->findParticleIndex(1)];
    const Particle& h6 = m_particles[m_template->findParticleIndex(6)];
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083460D3..083461AA: norm uses live differences, scaling reloads fields.
    using namespace constraint_arithmetic;
    // 08346121..08346138: the signed squared-minus-one stores before FABS.
    return ragdoll_axis_arithmetic::normalised(sub(wide(h1.m_position.x),wide(h6.m_position.x)),
        sub(wide(h1.m_position.y),wide(h6.m_position.y)),sub(wide(h1.m_position.z),wide(h6.m_position.z)));
#else
    Vec3 right;
    right.x = h1.m_position.x - h6.m_position.x;
    right.y = h1.m_position.y - h6.m_position.y;
    right.z = h1.m_position.z - h6.m_position.z;
    normalizeShipped(right);
    return right;
#endif
}

Vec3 RagDoll::getUp()
{
    const Vec3 right = getRight();
    const Vec3 forward = getForward();
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083461DF..083462CA: cross products remain live through the norm.
    using namespace constraint_arithmetic;
    // 08346247..0834625E has the same signed difference store as getRight.
    return ragdoll_axis_arithmetic::normalised(sub(mul(wide(right.y),wide(forward.z)),mul(wide(right.z),wide(forward.y))),
        sub(mul(wide(right.z),wide(forward.x)),mul(wide(right.x),wide(forward.z))),
        sub(mul(wide(forward.y),wide(right.x)),mul(wide(forward.x),wide(right.y))));
#else
    Vec3 up;
    up.x = right.y * forward.z - right.z * forward.y;
    up.y = right.z * forward.x - forward.z * right.x;
    up.z = forward.y * right.x - forward.x * right.y;
    normalizeShipped(up);
    return up;
#endif
}


// Rebuilds particles from transformed skeleton bones and seeds history with 0.015 seconds of velocity.
// rd_netBoneEnable selects network control for bones 1, 6, 15, and 31.

void RagDoll::reset(const Mat4& transform, const Vec3& velocity)
{
    m_template->m_active = false;
    m_particles.clear();
    m_tempLogAge = 0.0f;           // [TEMP]
    m_tempLogNext = 0.0f;          // [TEMP]
    m_solveStep = ragdollBaseStep();
    m_lastStep = 0.0f;
    m_muscleAge = 0.0f;
    m_muscleOn = false;
    m_headHit = true;
    m_deathKind = DEATH_NONE;
    m_deathAge = 0.0f;
    m_age = 0.0f;
    m_touching = 0;
    m_tempArmSwing = m_tempArmTwist = m_tempLegCalm = 0;          // [TEMP]
    m_tempArmTwistMax = m_tempLegCalmMax = 0.0f;                  // [TEMP]
    m_tempHyperMax[0] = m_tempHyperMax[1] = 0.0f;                 // [TEMP]
    m_tempHyperAt[0] = m_tempHyperAt[1] = -1.0f;                  // [TEMP]
    m_tempKnee2[0] = m_tempKnee2[1] = -999.0f;                    // [TEMP]
    m_tempHyper5[0] = m_tempHyper5[1] = 0;                        // [TEMP]
    hfe::tempragdoll::line("reset rd=%p velocity=%.2f,%.2f,%.2f step=%.6f switches=%04x fromServer=%d kick=%.2f damping=%.2f",
                           static_cast<void*>(this), velocity.x, velocity.y, velocity.z, ragdollBaseStep(),   // [TEMP]
                           ragdoll_settings::enabledMask(), ragdoll_settings::hasServerMask() ? 1 : 0,
                           ragdoll_settings::tuning().kickSpeed, ragdoll_settings::tuning().damping);

    Vec3 inherit;
    inherit.x = velocity.x * 0.015f;
    inherit.y = velocity.y * 0.015f;
    inherit.z = velocity.z * 0.015f;
    // [CHOSEN, not recovered] The inherited speed is set as one step's displacement (0.015 of the
    // velocity, tuned at ragdoll_dT steps); off retail it is scaled by the step ratio so the body
    // leaves at the same speed.
    if (!hfe::tickrate::isRetailRate())
    {
        const float ratio = ragdollStepRatio();
        inherit.x *= ratio;
        inherit.y *= ratio;
        inherit.z *= ratio;
    }

    const std::vector<Particle>& source = m_template->m_particles;
    const int mask = *rd_netBoneEnable;
    for (size_t k = 0; k < source.size(); ++k)
    {
        const int bone = source[k].m_bone;
        const Mat4& boneMat = bone < 0 ? Mat4::getIdentity() : m_skeleton->m_transforms[bone];
        const float bx = boneMat.m[12];
        const float by = boneMat.m[13];
        const float bz = boneMat.m[14];
        const float* const t = transform.m;
        Vec3 world;
#if DEDICATED && !defined(_MSC_VER)
        const auto live=simulation_arithmetic::worldPoint(t,Vec3{bx,by,bz});
        world={bf2x87::store(live.x),bf2x87::store(live.y),bf2x87::store(live.z)};
#else
        world.y = t[9] * bz + t[5] * by + t[1] * bx + t[13];
        world.x = t[4] * by + t[0] * bx + t[8] * bz + t[12];
        world.z = bz * t[10] + bx * t[2] + by * t[6] + t[14];
#endif

        Particle p = source[k];
        // [CHOSEN, not recovered] The remapped masses (ragDoll.openbf2Mass), taken when the body starts.
        if (ragdoll_settings::enabled(ragdoll_settings::SW_MASSES) && bone >= 0 && bone < 64
            && ragdoll_settings::tuning().mass[bone] > 0.0f)
            p.m_mass = ragdoll_settings::tuning().mass[bone];
        p.m_position = world;
#if DEDICATED && !defined(_MSC_VER)
        p.m_oldPosition={bf2x87::store(bf2x87::sub(live.x,bf2x87::wide(inherit.x))),
            bf2x87::store(bf2x87::sub(live.y,bf2x87::wide(inherit.y))),
            bf2x87::store(bf2x87::sub(live.z,bf2x87::wide(inherit.z)))};
#else
        p.m_oldPosition.x = world.x - inherit.x;
        p.m_oldPosition.y = world.y - inherit.y;
        p.m_oldPosition.z = world.z - inherit.z;
#endif
        if ((bone == 1 && (mask & 1)) || (bone == 6 && (mask & 2))
            || (bone == 15 && (mask & 4)) || (bone == 31 && (mask & 8)))
            p.m_netControlled = true;
        m_particles.push_back(p);
    }
    captureStartShape();                            // [CHOSEN, not recovered] step 3
    tempCorpseReset();                              // [TEMP]
}


// Advances the ragdoll simulation and returns its center.
// Inactive or not-yet-synchronized instances update center tracking without a simulation step.

const Vec3& RagDoll::update(float dt)
{
    typedef hfe::world::object_detail::LayoutAccess L;
#if DEDICATED && !defined(_MSC_VER)
    using namespace hfe::world::response_arithmetic;
#endif

    float step = ragdollBaseStep();                        // [CHOSEN, not recovered] *rd_dT at 30 Hz
    if (m_updateMode > 0)
        step = ragdollBaseStep() * 1.5f;
    const float scaled = dt * *rd_slowMotion;

    if (m_template->m_distanceConstraints.empty())
        return m_position;

    if (scaled < 0.0f || m_exited)
    {
        m_position = getCenter().m_position;
        return m_position;
    }

    bool awake;
    if (!m_isClient)
    {
        awake = m_awake;
    }
    else
    {
        if (m_firstNetState)
        {
            m_position = getCenter().m_position;
            return m_position;
        }
        awake = m_awake;
        if (awake && m_clientTimer > 0.0f)
        {
#if DEDICATED && !defined(_MSC_VER)
            const Real next=sub(wide(m_clientTimer),wide(scaled));
            m_clientTimer=store(next);
            if (greaterEqual(wide(0),next))
#else
            m_clientTimer -= scaled;
            if (m_clientTimer <= 0.0f)
#endif
            {
                m_clientTimer = 0.0f;
                setIsClient(false);
                awake = m_awake;
            }
        }
    }

    if (hasPins())
    {
        wakeUp();                                   // [CHOSEN, not recovered] a hanging body does not sleep
        awake = true;
    }

    if (awake)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 08346898..083468EC: FSTS preserves the accumulator for the quotient/remainder.
        const Real accumulator=add(wide(m_stepAccumulator),wide(scaled));
        m_stepAccumulator=store(accumulator);
#else
        m_stepAccumulator += scaled;
#endif
        m_collisionTimer += scaled;
#if DEDICATED && !defined(_MSC_VER)
        if (greaterEqual(accumulator,wide(step)))
#else
        if (m_stepAccumulator >= step)
#endif
        {
#if DEDICATED && !defined(_MSC_VER)
            int n=toIntTruncate(wide(store(div(accumulator,wide(step)))));
            m_stepAccumulator=store(sub(accumulator,mul(wide(store(wide(n))),wide(step))));
#else
            int n = static_cast<int>(m_stepAccumulator / step);
            m_stepAccumulator -= static_cast<float>(n) * step;
#endif
            for (; n > 0; --n)
            {
                if (m_ignoreTime > 0.0f)            // [CHOSEN, not recovered] SW_SEAT_EXIT
                    m_ignoreTime -= step;
                if (m_gravityOverTime > 0.0f)
                {
#if DEDICATED && !defined(_MSC_VER)
                    const Real next=add(wide(m_gravityTime),wide(step));
                    m_gravityTime=store(next);
                    if (greaterEqual(next,wide(m_gravityOverTime)))
#else
                    m_gravityTime += step;
                    if (m_gravityTime >= m_gravityOverTime)
#endif
                        m_gravityTime = m_gravityOverTime;
                }
                // [CHOSEN, not recovered] Positions hold speed as a displacement per step; a new
                // step length (update mode, tick rate) would otherwise change every speed.
                if (ragdoll_settings::enabled(ragdoll_settings::SW_STEP_RESCALE) && m_lastStep > 0.0f
                    && fabsf(step - m_lastStep) > 1e-6f)
                    rescaleSpeeds(step / m_lastStep);
                m_lastStep = step;
                m_solveStep = step;
                if (m_age <= 0.0f && ragdoll_settings::enabled(ragdoll_settings::SW_POSE_FIT))
                    fitStartPose();                 // [CHOSEN, not recovered]
                m_age += step;
                accumulateForces();
                verlet(step);
                if (!hasPins())                     // [CHOSEN, not recovered] a hung body swings as before
                    dampRelativeMotion(step);
                applyLegFriction(step);             // [CHOSEN, not recovered] SW_LEG_FRICTION
                if (deathModelOn() && !hasPins())
                    applyDeathMotion(step);         // [CHOSEN, not recovered] RagDollDeath.cpp
                else
                    applyMuscle(step);              // [CHOSEN, not recovered] step 3
                m_touching = 0;
                satisfyConstraints();
                applyLegCalm(step);                 // [CHOSEN, not recovered] SW_LEG_CALM
                applySettle(step);                  // [CHOSEN, not recovered] SW_SETTLE
                tempLogMotion(step);                // [TEMP]
                tempCorpseSample();                 // [TEMP]
                tempStepSample(step);               // [TEMP]
            }
        }

        const Vec3 centre = getCenter().m_position;
#if DEDICATED && !defined(_MSC_VER)
        if (!greater(wide(*rd_sleep),wide(0)))
#else
        if (*rd_sleep <= 0.0f)
#endif
        {
            m_awake = true;
        }
        else
        {
#if DEDICATED && !defined(_MSC_VER)
            const Vector delta=difference(centre,m_position);
            stored(delta);
            const Real limit=wide(*rd_sleepDelta);
            if (greater(add(mul(delta.z,delta.z),add(mul(delta.x,delta.x),mul(delta.y,delta.y))),mul(limit,limit)))
#else
            const float mx = centre.x - m_position.x;
            const float my = centre.y - m_position.y;
            const float mz = centre.z - m_position.z;
            float delta = *rd_sleepDelta;
            // [CHOSEN, not recovered] Retail compares the movement of one call with a distance, so
            // the wake speed grows with the rate of calls (4 x at a 120 Hz server). Off retail the
            // distance is scaled to the call's length: the same speed as at 30 calls a second.
            if (ragdoll_settings::enabled(ragdoll_settings::SW_SLEEP_FIX) && !hfe::tickrate::isRetailRate())
                delta *= scaled / hfe::tickrate::kRetailTickSeconds;
            if (mz * mz + my * my + mx * mx > delta * delta)
#endif
            {
                wakeUp();
                tempWake("move");                   // [TEMP]
            }
            else
            {
#if DEDICATED && !defined(_MSC_VER)
                const Real next=sub(wide(m_sleepTimer),wide(scaled));
                m_sleepTimer=store(next);
                if (greaterEqual(wide(0),next))
#else
                m_sleepTimer -= scaled;
                if (m_sleepTimer <= 0.0f)
#endif
                {
                    m_sleepTimer = 0.0f;
                    if (m_awake)
                    {
                        hfe::tempragdoll::line("sleep rd=%p client=%d t=%.2f", static_cast<void*>(this),   // [TEMP]
                                               m_isClient ? 1 : 0, m_tempLogAge);
                        m_tempCorpse.sleep = m_tempLogAge;   // [TEMP]
                        tempCorpseEnd("sleep");              // [TEMP]
                        m_awake = false;
                    }
                }
            }
        }
        m_position = centre;
    }
    else
    {
#if DEDICATED && !defined(_MSC_VER)
        const Real next=add(wide(m_stepAccumulator),wide(scaled));
        m_stepAccumulator=store(next);
        if (greaterEqual(next,wide(0.033333335f)))
#else
        m_stepAccumulator += scaled;
        if (m_stepAccumulator >= hfe::tickrate::kRetailTickSeconds)   // [CHOSEN] collision gather stays at 30 Hz
#endif
        {
            m_stepAccumulator = 0.0f;
            getCollidingObjects();
            for (size_t i = 0; i < m_objects.size(); ++i)
            {
                hfe::world::IObject* const object = m_objects[i];
                if (!object)
                    continue;
                if (object->getTemplate()->getClassID() == hfe::world::CID_TriggerableTargetTemplate)
                {
                    wakeUp();
                    tempWake("trigger");            // [TEMP]
                }
                hfe::world::IPhysicsNode* const node =
                    static_cast<hfe::world::IPhysicsNode*>(L::physicsNode(object));      // +0x44
                if (!node)
                    continue;
                if (node->getIsSleeping())
                    continue;
                if (!node->getIsMobile())
                    continue;
                const Vec3& speed = node->getPositionalSpeed();
#if DEDICATED && !defined(_MSC_VER)
                const Vector velocity=load(speed);
                stored(velocity);
                if (greater(wide(0.001f),add(mul(velocity.z,velocity.z),add(mul(velocity.y,velocity.y),mul(velocity.x,velocity.x)))))
#else
                if (speed.z * speed.z + speed.y * speed.y + speed.x * speed.x < 0.001f)
#endif
                    continue;
                wakeUp();
                tempWake("object");                 // [TEMP]
            }
            restoreCollidingObjects();
        }
    }

    if (m_template->m_drawConstraints)
        drawConstraints();
    return m_position;
}


// Leaving client mode after a network update promotes received positions, clears forces, and solves constraints once.

void RagDoll::setIsClient(bool isClient)
{
    if (isClient == m_isClient)
        return;
    hfe::tempragdoll::line("mode rd=%p client=%d->%d t=%.2f firstState=%d", static_cast<void*>(this),   // [TEMP]
                           m_isClient ? 1 : 0, isClient ? 1 : 0, m_tempLogAge, m_firstNetState ? 1 : 0);
    if (m_isClient && !isClient && m_tempCorpse.handover < 0.0f)   // [TEMP]
        m_tempCorpse.handover = m_tempLogAge;
    if (!isClient)
    {
        if (m_isClient && !m_firstNetState)
        {
            for (size_t i = 0; i < m_particles.size(); ++i)
            {
                Particle& p = m_particles[i];
                if (!p.m_netControlled)
                    continue;
                const Vec3 cur = p.m_position;
                p.m_position = p.m_netPosition;
                p.m_oldPosition = cur;
                setVec(p.m_acceleration, 0.0f, 0.0f, 0.0f);
                setVec(p.m_force, 0.0f, 0.0f, 0.0f);
            }
            satisfyConstraints();
        }
        m_clientTimer = 0.0f;
    }
    m_isClient = isClient;
}


// Ragdoll state uses a nine-bit length prefix. The first controlled particle is uncompressed;
// subsequent positions use the configured relative encoding.

void RagDoll::skipCurrentState(hfe::io::BitStream* stream)
{
    unsigned int payloadBits = 0;
    stream->readBits(&payloadBits, 9);
    stream->skipBits(payloadBits);
}

void RagDoll::writeCurrentState(hfe::io::BitStream* stream)
{
    hfe::io::BSPosition mark;
    mark.m_unknown00 = 0;
    mark.m_unknown08 = 0;
    if (stream->m_readWriteSwitch == 1)
    {
        mark.m_readWriteSwitch = 1;
        mark.m_position = stream->getBitPosition();
    }
    else
    {
        mark.m_readWriteSwitch = stream->m_readWriteSwitch;
        mark.m_position = stream->getBitPosition();
    }
    stream->skipBits(9);
    const unsigned int start = stream->getBitPosition();

    const Vec3* reference = 0;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        const Particle& p = m_particles[i];
        if (!p.m_netControlled)
            continue;
        if (i)
        {
            stream->writeCompressedVector2(p.m_position, *reference, 0.01f);
        }
        else
        {
            reference = &p.m_position;
            stream->writeBits(&p.m_position.x, 32);
            stream->writeBits(&p.m_position.y, 32);
            stream->writeBits(&p.m_position.z, 32);
        }
    }

    unsigned int payloadBits = stream->getBitPosition() - start;
    stream->setWritePosition(mark);
    stream->writeBits(&payloadBits, 9);
    stream->resetWritePosition();
}

void RagDoll::readCurrentState(hfe::io::BitStream* stream)
{
    m_clientTimer = 0.3f;
    setIsClient(true);
    wakeUp();

    unsigned int payloadBits = 0;
    stream->readBits(&payloadBits, 9);

    Vec3 offset;                    // [CHOSEN, not recovered] sum of the first state's position errors
    setVec(offset, 0.0f, 0.0f, 0.0f);
    float worst = 0.0f;             // [TEMP]
    float tempStateError = 0.0f;    // [TEMP] the largest gap between a networked particle and its state
    int controlled = 0;
    const Vec3* reference = 0;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        if (!p.m_netControlled)
            continue;
        if (i)
        {
            p.m_netPosition = stream->readCompressedVector2(*reference, 0.01f);
        }
        else
        {
            Vec3 v;
            setVec(v, 0.0f, 0.0f, 0.0f);
            stream->readBits(&v.x, 32);
            stream->readBits(&v.y, 32);
            stream->readBits(&v.z, 32);
            p.m_netPosition = v;
            reference = &p.m_netPosition;
        }
        const float tempError = vecLength(vecSub(p.m_netPosition, p.m_position));   // [TEMP]
        if (tempError > tempStateError)
            tempStateError = tempError;
        if (m_firstNetState)
        {
            const float dx = p.m_netPosition.x - p.m_position.x;
            const float dy = p.m_netPosition.y - p.m_position.y;
            const float dz = p.m_netPosition.z - p.m_position.z;
            offset.x += dx;
            offset.y += dy;
            offset.z += dz;
            const float distance = sqrtf(dx * dx + dy * dy + dz * dz);   // [TEMP]
            if (distance > worst)
                worst = distance;
            ++controlled;
            p.m_position = p.m_netPosition;
        }
    }
    // [CHOSEN, not recovered] Retail moves only the networked particles (hips and shoulders) to the
    // first state, and the constraints then drag the nine others after them. Move the whole body by
    // the mean offset instead; the history positions move too, so no speed comes from the jump.
    if (m_firstNetState && controlled > 0)
    {
        const float share = 1.0f / static_cast<float>(controlled);
        offset.x *= share;
        offset.y *= share;
        offset.z *= share;
        if (ragdoll_settings::enabled(ragdoll_settings::SW_FIRST_SNAP))
        {
            for (size_t i = 0; i < m_particles.size(); ++i)
            {
                Particle& p = m_particles[i];
                if (!p.m_netControlled)
                {
                    p.m_position.x += offset.x;
                    p.m_position.y += offset.y;
                    p.m_position.z += offset.z;
                }
                p.m_oldPosition.x += offset.x;
                p.m_oldPosition.y += offset.y;
                p.m_oldPosition.z += offset.z;
            }
        }
        m_tempCorpse.fromNet = true;                 // [TEMP]
        m_tempCorpse.firstOffset = sqrtf(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);   // [TEMP]
        m_tempCorpse.firstWorst = worst;             // [TEMP]
        hfe::tempragdoll::line("firststate rd=%p t=%.2f offset=%.3f,%.3f,%.3f worst=%.3f rigid=%d",   // [TEMP]
                               static_cast<void*>(this), m_tempLogAge, offset.x, offset.y, offset.z, worst,
                               ragdoll_settings::enabled(ragdoll_settings::SW_FIRST_SNAP) ? 1 : 0);
    }
    tempNetState(tempStateError, m_firstNetState);   // [TEMP]
    m_firstNetState = false;
}

// The hip particle. aborts without one - as shipped.
RagDoll::Particle& RagDoll::getCenter()
{
    const int index = m_template->findParticleIndex(6);
    if (index == -1)
        std::abort();
    return m_particles[index];
}


// [CHOSEN, not recovered] A point from an object's frame to the world, and back. The same row-vector
// layout RagDoll::reset and getCollidingObjects use; the way back takes the inverse rotation of the
// offset from the object's origin.
namespace {

Vec3 pointToWorld(const Mat4& t, const Vec3& p)
{
    Vec3 world;
    world.x = t.m[0] * p.x + t.m[4] * p.y + t.m[8] * p.z + t.m[12];
    world.y = t.m[1] * p.x + t.m[5] * p.y + t.m[9] * p.z + t.m[13];
    world.z = t.m[2] * p.x + t.m[6] * p.y + t.m[10] * p.z + t.m[14];
    return world;
}

Vec3 pointToLocal(const Mat4& abs, const Mat4& inv, const Vec3& p)
{
    const float dx = p.x - abs.m[12];
    const float dy = p.y - abs.m[13];
    const float dz = p.z - abs.m[14];
    Vec3 local;
    local.x = inv.m[0] * dx + inv.m[4] * dy + inv.m[8] * dz;
    local.y = inv.m[1] * dx + inv.m[5] * dy + inv.m[9] * dz;
    local.z = inv.m[2] * dx + inv.m[6] * dy + inv.m[10] * dz;
    return local;
}

} // namespace

void RagDoll::pinParticleToObject(int bone, hfe::world::IObject* anchor)
{
    Vec3 position;
    if (anchor && getParticlePosition(bone, position))
        pinParticleAt(bone, anchor,
                      pointToLocal(anchor->getAbsoluteTransformation(),
                                   anchor->getInvAbsoluteTransformation(), position),
                      1.0f);
}

void RagDoll::pinParticleAt(int bone, hfe::world::IObject* anchor, const Vec3& local, float strength,
                            float slack)
{
    if (!anchor || strength <= 0.0f)
        return;
    const int index = m_template->findParticleIndex(bone);
    if (index < 0)
        return;

    Pin pin;
    pin.m_particle = index;
    pin.m_active = true;
    pin.m_strength = strength < 1.0f ? strength : 1.0f;
    pin.m_anchor = anchor->getWeakPtr();
    pin.m_local = local;
    pin.m_slack = slack;
    m_pins.push_back(pin);
    endMuscle("pinned");
    wakeUp();
}

bool RagDoll::getParticlePosition(int bone, Vec3& position) const
{
    const int index = m_template->findParticleIndex(bone);
    if (index < 0)
        return false;
    position = m_particles[index].m_position;
    return true;
}

// [CHOSEN, not recovered] The bent head is found in the trunk's own frame: up from the hips to the
// shoulders, the axis from shoulder 31 to shoulder 15, and forward = up x axis (the face side).
void RagDoll::bendNeck(float degrees)
{
    m_neckBent = false;
    m_neckEase = 0.0f;
    const int bones[5] = { 47, 1, 6, 15, 31 };
    Vec3 p[5];
    for (int i = 0; i < 5; ++i)
        if (!getParticlePosition(bones[i], p[i]))
            return;
    if (degrees <= 0.0f)
        return;

    Vec3 shoulders, axis, up;
    shoulders.x = 0.5f * (p[3].x + p[4].x);
    shoulders.y = 0.5f * (p[3].y + p[4].y);
    shoulders.z = 0.5f * (p[3].z + p[4].z);
    axis.x = p[3].x - p[4].x;
    axis.y = p[3].y - p[4].y;
    axis.z = p[3].z - p[4].z;
    const float width = sqrtf(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
    if (width <= 1e-4f)
        return;
    axis.x /= width;
    axis.y /= width;
    axis.z /= width;
    up.x = shoulders.x - 0.5f * (p[1].x + p[2].x);
    up.y = shoulders.y - 0.5f * (p[1].y + p[2].y);
    up.z = shoulders.z - 0.5f * (p[1].z + p[2].z);
    const float across = up.x * axis.x + up.y * axis.y + up.z * axis.z;
    up.x -= axis.x * across;
    up.y -= axis.y * across;
    up.z -= axis.z * across;
    const float height = sqrtf(up.x * up.x + up.y * up.y + up.z * up.z);
    if (height <= 1e-4f)
        return;
    up.x /= height;
    up.y /= height;
    up.z /= height;
    Vec3 forward;
    forward.x = up.y * axis.z - up.z * axis.y;
    forward.y = up.z * axis.x - up.x * axis.z;
    forward.z = up.x * axis.y - up.y * axis.x;

    Vec3 neck;
    neck.x = p[0].x - shoulders.x;
    neck.y = p[0].y - shoulders.y;
    neck.z = p[0].z - shoulders.z;
    const float side = neck.x * axis.x + neck.y * axis.y + neck.z * axis.z;
    const float square = neck.x * neck.x + neck.y * neck.y + neck.z * neck.z - side * side;
    if (square <= 1e-8f)
        return;
    const float radius = sqrtf(square);
    const float angle = degrees * 0.01745329252f;
    const float rise = radius * cosf(angle);
    const float reach = radius * sinf(angle);
    Vec3 bent;
    bent.x = shoulders.x + axis.x * side + up.x * rise + forward.x * reach;
    bent.y = shoulders.y + axis.y * side + up.y * rise + forward.y * reach;
    bent.z = shoulders.z + axis.z * side + up.z * rise + forward.z * reach;
    for (int i = 0; i < 2; ++i)
    {
        const float dx = bent.x - p[1 + i].x;
        const float dy = bent.y - p[1 + i].y;
        const float dz = bent.z - p[1 + i].z;
        m_neckLength[i] = sqrtf(dx * dx + dy * dy + dz * dz);
    }
    m_neckBent = true;
    wakeUp();
}

float RagDoll::constraintLength(int a, int b, float length) const
{
    if (m_neckEase <= 0.0f)
        return length;
    const int head = m_template->findParticleIndex(47);
    const int hips[2] = { m_template->findParticleIndex(1), m_template->findParticleIndex(6) };
    for (int i = 0; i < 2; ++i)
        if ((a == head && b == hips[i]) || (b == head && a == hips[i]))
            return length + (m_neckLength[i] - length) * m_neckEase;
    return length;
}

void RagDoll::moveBy(const Vec3& offset)
{
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        p.m_position.x += offset.x;
        p.m_position.y += offset.y;
        p.m_position.z += offset.z;
        p.m_oldPosition.x += offset.x;
        p.m_oldPosition.y += offset.y;
        p.m_oldPosition.z += offset.z;
    }
    m_position.x += offset.x;
    m_position.y += offset.y;
    m_position.z += offset.z;
    wakeUp();
}

void RagDoll::releasePins(float horizontalKeep, const Vec3* push)
{
    for (size_t i = 0; i < m_pins.size(); ++i)
        m_pins[i].m_active = false;
    changeSpeed(horizontalKeep, push);
}

void RagDoll::releasePulls(float horizontalKeep, const Vec3* push)
{
    for (size_t i = 0; i < m_pins.size(); ++i)
        if (m_pins[i].m_strength < 1.0f)
            m_pins[i].m_active = false;
    changeSpeed(horizontalKeep, push);
}

void RagDoll::changeSpeed(float horizontalKeep, const Vec3* push)
{
    if (horizontalKeep >= 1.0f && !push)
        return;
    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Particle& p = m_particles[i];
        p.m_oldPosition.x = p.m_position.x - (p.m_position.x - p.m_oldPosition.x) * horizontalKeep;
        p.m_oldPosition.z = p.m_position.z - (p.m_position.z - p.m_oldPosition.z) * horizontalKeep;
        p.m_lastMove.x *= horizontalKeep;
        p.m_lastMove.z *= horizontalKeep;
        if (push && (p.m_bone == 47 || p.m_bone == 15 || p.m_bone == 31))   // head and shoulders
        {
            // [CHOSEN, not recovered] The push is a speed, stored as one step's displacement.
            const float dt = ragdoll_settings::enabled(ragdoll_settings::SW_STEP_RESCALE) ? ragdollBaseStep() : *rd_dT;
            p.m_oldPosition.x -= push->x * dt;
            p.m_oldPosition.z -= push->z * dt;
            p.m_lastMove.x += push->x * dt;
            p.m_lastMove.z += push->z * dt;
        }
    }
    wakeUp();
}

bool RagDoll::hasPins() const
{
    for (size_t i = 0; i < m_pins.size(); ++i)
        if (m_pins[i].m_active)
            return true;
    return false;
}

// Puts every pinned particle back on its point and stops it. Runs at the end of each constraint
// round, so the pins win over the constraints and the body hangs from them.
void RagDoll::applyPins()
{
    // [CHOSEN, not recovered] bendNeck eases in: a jump of the lengths would kick the head
    if (m_neckBent && m_neckEase < 1.0f)
        m_neckEase = m_neckEase + 0.01f < 1.0f ? m_neckEase + 0.01f : 1.0f;

    for (size_t i = 0; i < m_pins.size();)
    {
        hfe::world::IObject* const anchor = m_pins[i].m_anchor.get();
        if (!anchor)
        {
            m_pins.erase(m_pins.begin() + i);
            continue;
        }
        if (!m_pins[i].m_active)
        {
            ++i;
            continue;
        }
        Particle& p = m_particles[m_pins[i].m_particle];
        Vec3 target = pointToWorld(anchor->getAbsoluteTransformation(), m_pins[i].m_local);
        // A pin never pulls a particle under the terrain (collision runs before the pins).
        if (hfe::world::heightmapCluster)
        {
            const float ground = reinterpret_cast<hfe::world::IHeightmapCluster*>(
                hfe::world::heightmapCluster)->getHeightInWorldCoords(target.x, target.z) + p.m_size;
            if (target.y < ground)
                target.y = ground;
        }
        const float strength = m_pins[i].m_strength;
        if (strength >= 1.0f && m_pins[i].m_slack > 0.0f)
        {
            // A joint: free inside the sphere, put back on its surface from outside.
            const float dx = target.x - p.m_position.x;
            const float dy = target.y - p.m_position.y;
            const float dz = target.z - p.m_position.z;
            const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance > m_pins[i].m_slack)
            {
                const float share = (distance - m_pins[i].m_slack) / distance;
                p.m_position.x += dx * share;
                p.m_position.y += dy * share;
                p.m_position.z += dz * share;
                p.m_oldPosition.x += dx * share * 0.5f;      // half is not turned into speed: damping
                p.m_oldPosition.y += dy * share * 0.5f;
                p.m_oldPosition.z += dz * share * 0.5f;
            }
        }
        else if (strength >= 1.0f)
        {
            p.m_position = target;
            p.m_oldPosition = target;
            setVec(p.m_lastMove, 0.0f, 0.0f, 0.0f);
        }
        else
        {
            // A pull: half of it is not turned into speed, which damps the swing.
            const float dx = (target.x - p.m_position.x) * strength;
            const float dy = (target.y - p.m_position.y) * strength;
            const float dz = (target.z - p.m_position.z) * strength;
            p.m_position.x += dx;
            p.m_position.y += dy;
            p.m_position.z += dz;
            p.m_oldPosition.x += dx * 0.5f;
            p.m_oldPosition.y += dy * 0.5f;
            p.m_oldPosition.z += dz * 0.5f;
        }
        ++i;
    }
}


// Writes ragdoll particle poses back to the skeleton's absolute bone transforms.

void RagDoll::applyOnSkeleton()
{
    static std::vector<Vec3> localSpaceCoords;

    RagDollTemplate* const t = m_template;
    const int centreIndex = t->findParticleIndex(6);
    if (centreIndex == -1)
        std::abort();
    const Vec3 centre = m_particles[centreIndex].m_position;

    for (size_t i = 0; i < m_particles.size(); ++i)
    {
        Vec3 l;
        l.x = m_particles[i].m_position.x - centre.x;
        l.y = m_particles[i].m_position.y - centre.y;
        l.z = m_particles[i].m_position.z - centre.z;
        localSpaceCoords.push_back(l);
    }

    const Vec3 forward = getForward();
    const Vec3 right = getRight();
    Vec3 legPlaneNormal;
    setVec(legPlaneNormal, 1.0f, 0.0f, 0.0f);
    Vec3 upHint;
    setVec(upHint, 1.0f, 0.0f, 0.0f);

    Skeleton* const sk = m_skeleton;
    // [CHOSEN, not recovered] The drawn arm's roll, always on (not behind SW_SHOULDER_LIMITS, which only
    // limits the simulated arm). The cross product of a nearly straight arm has no stable direction,
    // which turned the shoulder inside out from one frame to the next. Lean on the middle position
    // then, and keep the roll inside the twist range.
    Vec3 armNormal[2];
    bool armNormalSet[2] = { false, false };
    Vec3 bodyRight, bodyUp, bodyForward, bodyHips, bodyShoulders;
    if (bodyFrame(bodyRight, bodyUp, bodyForward, bodyHips, bodyShoulders))
    {
        for (int side = 0; side < 2; ++side)
        {
            const int bone = side == 0 ? 15 : 31;
            const int iShoulder = t->findParticleIndex(bone);
            const int iElbow = t->findParticleIndex(bone + 1);
            const int iHand = t->findParticleIndex(side == 0 ? 19 : 34);
            Vec3 axis = vecSub(localSpaceCoords[iElbow], localSpaceCoords[iShoulder]);
            const Vec3 lower = vecSub(localSpaceCoords[iHand], localSpaceCoords[iElbow]);
            const float upperLength = vecLength(axis);
            const float lowerLength = vecLength(lower);
            if (upperLength <= 1e-4f || lowerLength <= 1e-4f)
                continue;
            axis = vecScale(axis, 1.0f / upperLength);
            Vec3 bend;
            if (!armNeutralBend(axis, vecScale(bodyRight, side == 0 ? 1.0f : -1.0f), bodyUp, bodyForward, bend))
                continue;
            const Vec3 square = vecSub(lower, vecScale(axis, vecDot(lower, axis)));
            const float bent = vecLength(square);
            const float share = clampf((bent / lowerLength - 0.1f) / 0.3f, 0.0f, 1.0f);
            if (share > 0.0f)
            {
                bool clamped = false;
                const Vec3 measured = twistClamped(axis, bend, vecScale(square, 1.0f / bent),
                                                   ragdoll_settings::tuning().shoulderTwist, clamped);
                const Vec3 mixed = vecAdd(vecScale(bend, 1.0f - share), vecScale(measured, share));
                if (vecLength(mixed) > 0.1f)
                    bend = mixed;
            }
            normalizeShipped(bend);
            armNormal[side] = vecCross(bend, axis);
            normalizeShipped(armNormal[side]);
            armNormalSet[side] = true;
        }
    }

    const std::vector<RagDollTemplate::BoneMapping>& mappings = t->m_boneMappings;
    for (size_t k = 0; k < mappings.size(); ++k)
    {
        const int bone = mappings[k].m_bone;
        const int partA = mappings[k].m_partA;
        const int partB = mappings[k].m_partB;

        Mat4 boneMat = bone < 0 ? Mat4::getIdentity() : sk->m_transforms[bone];
        Vec3 translation;
        setVec(translation, boneMat.m[12], boneMat.m[13], boneMat.m[14]);

        const int ia = t->findParticleIndex(bone < 0 ? -bone : bone);
        const int ib = t->findParticleIndex(partA < 0 ? -partA : partA);
        const int ic = t->findParticleIndex(partB < 0 ? -partB : partB);

        Vec3 dir;
        if (ia < 0)
        {
            Vec3 pa, pb;
            if (ib < 0)
            {
                const int j = partA < 0 ? -partA : partA;
                const Mat4& mA = j < 0 ? Mat4::getIdentity() : sk->m_transforms[j];
                setVec(pa, mA.m[12], mA.m[13], mA.m[14]);
            }
            else
                pa = localSpaceCoords[ib];
            if (ic < 0)
            {
                const int j = partB < 0 ? -partB : partB;
                const Mat4& mB = j < 0 ? Mat4::getIdentity() : sk->m_transforms[j];
                setVec(pb, mB.m[12], mB.m[13], mB.m[14]);
            }
            else
                pb = localSpaceCoords[ic];

#if DEDICATED && !defined(_MSC_VER)
            dir=skeleton_arithmetic::normal(skeleton_arithmetic::difference(pb,pa));
#else
            dir.x = pb.x - pa.x;
            dir.y = pb.y - pa.y;
            dir.z = pb.z - pa.z;
            normalizeShipped(dir);
#endif
            if (!(partA < 0 || partB < 0))
            {
#if DEDICATED && !defined(_MSC_VER)
                translation=skeleton_arithmetic::translate(pa,dir,t->getBoneDistance(partA,bone < 0 ? -bone : bone));
#else
                const float dist = t->getBoneDistance(partA, bone < 0 ? -bone : bone);
                translation.x = pa.x + dir.x * dist;
                translation.y = pa.y + dir.y * dist;
                translation.z = pa.z + dir.z * dist;
#endif
            }
        }
        else
        {
            if (partA >= 0 && partB >= 0)
                translation = localSpaceCoords[ia];
#if DEDICATED && !defined(_MSC_VER)
            dir=skeleton_arithmetic::normal(skeleton_arithmetic::difference(localSpaceCoords[ic],localSpaceCoords[ib]));
#else
            dir.x = localSpaceCoords[ic].x - localSpaceCoords[ib].x;
            dir.y = localSpaceCoords[ic].y - localSpaceCoords[ib].y;
            dir.z = localSpaceCoords[ic].z - localSpaceCoords[ib].z;
            normalizeShipped(dir);
#endif

            if (bone == 1 || bone == 6)
            {
                const int i2 = t->findParticleIndex(bone + 1);
                const int i4 = t->findParticleIndex(bone + 3);
#if DEDICATED && !defined(_MSC_VER)
                legPlaneNormal=skeleton_arithmetic::legNormal(localSpaceCoords[i2],localSpaceCoords[i4],translation);
#else
                const float ax = localSpaceCoords[i2].x - translation.x;
                const float ay = localSpaceCoords[i2].y - translation.y;
                const float az = localSpaceCoords[i2].z - translation.z;
                const float bx = localSpaceCoords[i4].x - translation.x;
                const float by = localSpaceCoords[i4].y - translation.y;
                const float bz = localSpaceCoords[i4].z - translation.z;
                legPlaneNormal.x = by * az - ay * bz;
                legPlaneNormal.y = bz * ax - az * bx;
                legPlaneNormal.z = bx * ay - ax * by;
                // [CHOSEN, not recovered] SW_LEG_ROLL. The cross product of a nearly straight leg has no
                // stable direction, and past straight it turns over: the drawn leg twisted at the hip.
                // Lean on the pelvis' side axis, which is this normal for a knee that bends forward.
                const float normalLength = vecLength(legPlaneNormal);
                normalizeShipped(legPlaneNormal);
                Vec3 thighRay, footRay;
                setVec(thighRay, ax, ay, az);
                setVec(footRay, bx, by, bz);
                const float lengths = vecLength(thighRay) * vecLength(footRay);
                if (ragdoll_settings::enabled(ragdoll_settings::SW_LEG_ROLL) && lengths > 1e-6f)
                {
                    const Vec3 axis = vecScale(footRay, 1.0f / vecLength(footRay));
                    Vec3 side = vecSub(right, vecScale(axis, vecDot(right, axis)));
                    const float sideLength = vecLength(side);
                    if (sideLength > 0.2f)
                    {
                        side = vecScale(side, 1.0f / sideLength);
                        float measured = 0.0f;       // share of the measured normal, 0..1
                        if (normalLength > 1e-6f)
                            measured = clampf((normalLength / lengths - 0.08f) / 0.27f, 0.0f, 1.0f)
                                       * clampf(2.0f * vecDot(legPlaneNormal, side), 0.0f, 1.0f);
                        legPlaneNormal = measured > 0.0f
                            ? vecAdd(vecScale(side, 1.0f - measured), vecScale(legPlaneNormal, measured))
                            : side;
                        normalizeShipped(legPlaneNormal);
                    }
                }
#endif
            }
        }

        if ((bone > 5 && bone <= 9) || (bone > 0 && bone <= 4))
            upHint = legPlaneNormal;
        if (bone == 0 || bone == 11 || bone == 12 || bone == 13 || bone == 45 || bone == 46 || bone == 47)
            setVec(upHint, -right.x, -right.y, -right.z);
        if (bone == 30)
            upHint = forward;
        if (bone == 14)
            setVec(upHint, -forward.x, -forward.y, -forward.z);
        if (bone >= 31 && bone <= 34)
        {
            const int i31 = t->findParticleIndex(31);
            const int i32 = t->findParticleIndex(32);
            const int i34 = t->findParticleIndex(34);
#if DEDICATED && !defined(_MSC_VER)
            const Vec3 n=skeleton_arithmetic::armNormal(localSpaceCoords[i32],localSpaceCoords[i34],localSpaceCoords[i31]);
            upHint=skeleton_arithmetic::hint(n,dir);
#else
            const float ax = localSpaceCoords[i32].x - localSpaceCoords[i31].x;
            const float ay = localSpaceCoords[i32].y - localSpaceCoords[i31].y;
            const float az = localSpaceCoords[i32].z - localSpaceCoords[i31].z;
            const float bx = localSpaceCoords[i34].x - localSpaceCoords[i31].x;
            const float by = localSpaceCoords[i34].y - localSpaceCoords[i31].y;
            const float bz = localSpaceCoords[i34].z - localSpaceCoords[i31].z;
            Vec3 n;
            n.x = az * by - bz * ay;
            n.y = bz * ax - az * bx;
            n.z = ay * bx - ax * by;
            normalizeShipped(n);
            if (armNormalSet[1])                  // [CHOSEN, not recovered] the drawn arm roll
                n = armNormal[1];
            upHint.x = n.y * dir.z - n.z * dir.y;
            upHint.y = n.z * dir.x - dir.z * n.x;
            upHint.z = dir.y * n.x - dir.x * n.y;
#endif
        }
        if (bone >= 15 && bone <= 19)
        {
            const int i15 = t->findParticleIndex(15);
            const int i16 = t->findParticleIndex(16);
            const int i19 = t->findParticleIndex(19);
#if DEDICATED && !defined(_MSC_VER)
            const Vec3 n=skeleton_arithmetic::armNormal(localSpaceCoords[i16],localSpaceCoords[i19],localSpaceCoords[i15]);
            upHint=skeleton_arithmetic::hint(n,dir);
#else
            const float ax = localSpaceCoords[i16].x - localSpaceCoords[i15].x;
            const float ay = localSpaceCoords[i16].y - localSpaceCoords[i15].y;
            const float az = localSpaceCoords[i16].z - localSpaceCoords[i15].z;
            const float bx = localSpaceCoords[i19].x - localSpaceCoords[i15].x;
            const float by = localSpaceCoords[i19].y - localSpaceCoords[i15].y;
            const float bz = localSpaceCoords[i19].z - localSpaceCoords[i15].z;
            Vec3 n;
            n.x = az * by - bz * ay;
            n.y = bz * ax - az * bx;
            n.z = ay * bx - ax * by;
            normalizeShipped(n);
            if (armNormalSet[0])                  // [CHOSEN, not recovered] the drawn arm roll
                n = armNormal[0];
            upHint.x = n.y * dir.z - n.z * dir.y;
            upHint.y = n.z * dir.x - dir.z * n.x;
            upHint.z = dir.y * n.x - dir.x * n.y;
#endif
        }

        Vec3 row0 = upHint;                       // makeOrthonormalBasis(forward = hint, up = axis)
        Vec3 row1 = dir;
        Vec3 row2;
        setVec(row2, 0.0f, 0.0f, 0.0f);
        row2.makeOrthonormalBasis(row0, row1);

        if (partA == partB)
        {
            // A leaf: its own local rotation under the parent's absolute transform.
            const Skeleton::Bone& leaf = sk->m_bones[partA];
            const int parent = sk->m_boneTemplates[partA].m_parentIndex;
            const Mat4& parentMat = parent < 0 ? Mat4::getIdentity() : sk->m_transforms[parent];
            Mat4 world;
            world.mult(leaf.m_transform, parentMat);
            for (int c = 0; c < 12; ++c)
                boneMat.m[c] = world.m[c];
        }
        else
        {
            boneMat.m[0] = row0.x; boneMat.m[1] = row0.y; boneMat.m[2]  = row0.z;
            boneMat.m[4] = row1.x; boneMat.m[5] = row1.y; boneMat.m[6]  = row1.z;
            boneMat.m[8] = row2.x; boneMat.m[9] = row2.y; boneMat.m[10] = row2.z;
        }
        boneMat.m[12] = translation.x;
        boneMat.m[13] = translation.y;
        boneMat.m[14] = translation.z;
        sk->m_transforms[bone] = boneMat;
    }

    for (int i = 0; i < sk->m_boneCount; ++i)
    {
        if (!t->m_lockedBones[i])
            continue;
        const Mat4 local = sk->m_bones[i].m_transform;
        const int parent = sk->m_boneTemplates[i].m_parentIndex;
        Mat4 absolute;
        if (parent < 0)
            absolute = (i + 1 < 0) ? Mat4::getIdentity() : sk->m_transforms[i + 1];   // shipped
        else
            absolute.mult(local, sk->m_transforms[parent]);
        sk->m_transforms[i] = absolute;
    }

    localSpaceCoords.clear();
}

// The lowest of foot 9, foot 4 and head 47.
Vec3 RagDoll::getLowestVisiblePosition()
{
    RagDollTemplate* const t = m_template;
    Vec3 lowest = m_particles[t->findParticleIndex(9)].m_position;
    const Vec3& foot4 = m_particles[t->findParticleIndex(4)].m_position;
    if (lowest.y > foot4.y)
        lowest = foot4;
    const Vec3& head = m_particles[t->findParticleIndex(47)].m_position;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08348A1B..08348A40 retains the selected foot on unordered (JBE).
    if (lowest.y > head.y)
#else
    if (!(lowest.y <= head.y))
#endif
        lowest = head;
    return lowest;
}

} // namespace anim
} // namespace dice
