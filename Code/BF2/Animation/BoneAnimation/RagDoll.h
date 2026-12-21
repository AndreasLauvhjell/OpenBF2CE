// Particle-and-constraint ragdoll using fixed-step Verlet integration.
// The server owns networked particle positions; client mode interpolates those particles
// While simulating the remaining ones. applyOnSkeleton maps the result back to bone transforms.
// The awake flag is true while simulating and false after settling.

#ifndef ANIMATION_BONEANIMATION_RAGDOLL_H     // [INFERRED] guard style
#define ANIMATION_BONEANIMATION_RAGDOLL_H

#include <vector>

#include "../../Core/WeakPtr.h"      // the parachute pin's anchor
#include "../../Math/Vec3.h"
#include "../../Math/Mat4.h"

namespace dice {

namespace hfe {
    namespace io { class BitStream; }
    namespace world { class IObject; }
}

namespace anim {

class RagDollTemplate;
class Skeleton;

// [CHOSEN, not recovered] What the death model knows about weapons (RagDollDeath.cpp).
namespace ragdoll_death {
// Strength of a killing hit from the weapon's template name: 1 = an assault rifle.
float weaponPower(const char* weaponName);
// A client learns the weapon from the kill event, before the body is made: kept until then.
void noteKill(const void* victim, float power);
float takeKill(const void* victim);                  // 0 = nothing noted
}

class RagDoll
{
public:

    // Particle state. Defaults use unit mass and rd_boneSize; reset places template particles on the skeleton.

    struct Particle
    {
        Particle();
        Particle(const hfe::Vec3& position, int bone, float mass, float size);

        /* +0x00 */ hfe::Vec3 m_position;
        /* +0x0C */ hfe::Vec3 m_oldPosition;      // verlet's previous position
        /* +0x18 */ hfe::Vec3 m_acceleration;     // rebuilt every step by accumulateForces
        /* +0x24 */ hfe::Vec3 m_lastMove;         // the previous step's displacement (verlet averages it in)
        /* +0x30 */ hfe::Vec3 m_netPosition;      // a client's interpolation target (readCurrentState)
        /* +0x3C */ hfe::Vec3 m_force;            // addForce accumulates here; verlet clears it
        /* +0x48 */ int   m_bone;                 // the skeleton bone id this particle stands for
        /* +0x4C */ float m_mass;                 // ctor 1.0 - the .con's second argument
        /* +0x50 */ float m_size;                 // capsule radius - rd_boneSize (1.5x for knees, body)
        /* +0x54 */ bool  m_netControlled;        // reset(): the bone is in the rd_netBoneEnable mask
        /* +0x55 */ bool  m_collided;             // checkCollisionConstraints: hit something this round
        /* +0x56 */ bool  m_byte56;               // never written - padding the copies carry along
        /* +0x57 */ bool  m_byte57;
    };

    // Records the collision the soldier's sound arm reads (getParticleCollision): +0x38 the impact
    // strength, +0x3C the material hit. Laid out as the two adjacent words the ELF keeps.
    struct ParticleCollision
    {
        float m_strength;
        int   m_material;
    };

    explicit RagDoll(RagDollTemplate& templ);
    ~RagDoll();

    // Restarts the sleep timer from rd_sleep and marks the ragdoll awake.
    void wakeUp();
    // bone >= 0: the force goes on that bone's particle. bone < 0: a "hit from the front" -
    // every particle takes the force, scaled by rd_expRotateForce, the head/spine/hip particles
    // (1, 2, 4, 6, 7, 9) taking it backwards along the ragdoll's forward axis instead. one-shot:
    // the first force after construction latches +0x18 and later ones are ignored.
    void addForce(int bone, const hfe::Vec3& force);
    // [CHOSEN, not recovered] The killing hit as a speed change: the bone's particle gains `speed`
    // (m/s), its neighbours half of it. Shares addForce's one-shot latch and ragdoll_enableForce.
    void addDeathKick(int bone, const hfe::Vec3& speed);

    // [CHOSEN, not recovered] The death model (RagDollDeath.cpp): true when it runs, and the killing
    // hit with the way the bullet travels, the soldier's speed and the weapon's strength (1 = rifle).
    bool deathModelOn() const;
    void startDeath(int bone, const hfe::Vec3& direction, float power);
    // The verlet velocity (position - old position) of a bone's particle, or the shared zero.
    // Returned through a function-local static, as in the ELF.
    const hfe::Vec3& getParticleSpeed(int bone);
    // Hands out the pending collision once and clears it; null when the template's criteria are
    // off (criteria1 < 0) or nothing is pending.
    const ParticleCollision* getParticleCollision();

    void verlet(float dt);
    void accumulateForces();
    void addHitImpact(Particle& particle, const hfe::Vec3& normal, int material);
    void checkCapsuleConstraints();
    void getCollidingObjects();
    static void restoreCollidingObjects();
    void checkCollisionCapsulesAgainstObjects();
    void checkCollisionConstraints();
    void checkDistanceConstraints();
    void checkDistanceLessThanConstraints();
    // Queues a coloured debug cylinder between the endpoints. Requires the DebugRenderer singleton.
    void drawDebugLine(const hfe::Vec3& from, const hfe::Vec3& to,
                       const hfe::Vec4& colour);
    void checkAngularConstraints();
    void checkLegAngularConstraints();
    void checkDihedralAngleConstraints();
    void satisfyConstraints();
    // Queues distance constraints in red; requires DebugRenderer when the list is nonempty.
    void drawConstraints();
    hfe::Vec3 getForward();
    hfe::Vec3 getRight();
    hfe::Vec3 getUp();
    // Rebuilds the particle set from the template, placing every particle on its bone's absolute
    // position under `transform`, and seeds the verlet velocity from `velocity` (0.015 s of it).
    void reset(const hfe::Mat4& transform, const hfe::Vec3& velocity);
    // the PER-frame step - see the .cpp. Returns the ragdoll's centre (the hip particle), which
    // is what Soldier::enableRagDoll parks the object at.
    const hfe::Vec3& update(float dt);
    void setIsClient(bool isClient);
    static void skipCurrentState(hfe::io::BitStream* stream);
    void writeCurrentState(hfe::io::BitStream* stream);
    void readCurrentState(hfe::io::BitStream* stream);
    // The particle of bone 6 (the hip). aborts when the template has none.
    Particle& getCenter();
    void applyOnSkeleton();
    // The lowest of the two feet (9, 4) and the head (47).
    hfe::Vec3 getLowestVisiblePosition();

    // [CHOSEN, not recovered] Holds the particle of a bone at its current place in the frame of an
    // object, so that it follows the object while the rest of the body hangs from it. Used for a dead
    // soldier in a parachute harness. A pin whose object is gone is dropped, and a ragdoll with pins
    // never goes to sleep. The body never collides with the anchor's root object, also after release.
    // releasePins scales every particle's speed by velocityKeep (1 = unchanged), for a soft landing.
    void pinParticleToObject(int bone, hfe::world::IObject* anchor);
    // The same with the held point given in the anchor's frame. strength 1 holds the particle on the
    // point; less pulls it that share of the way each constraint round, which stiffens the body.
    // slack > 0 (with strength 1) is a joint: the particle moves freely within that distance of the point.
    void pinParticleAt(int bone, hfe::world::IObject* anchor, const hfe::Vec3& local, float strength,
                       float slack = 0.0f);
    // False when the ragdoll has no particle for the bone.
    bool getParticlePosition(int bone, hfe::Vec3& position) const;
    // Moves every particle by offset without changing its speed.
    void moveBy(const hfe::Vec3& offset);
    // Turns the head forward by degrees from in line with the trunk and keeps it there: the two head-to-hip
    // distances change to the bent pose, eased in over about half a second. 0 restores them.
    void bendNeck(float degrees);
    // [CHOSEN, not recovered] While pins hold the body, the retail knee rule (at least 30 degrees of bend)
    // stays off, so the leg pins alone shape the legs.
    void holdLegs(bool held) { m_legsHeld = held; }
    // horizontalKeep scales every particle's speed across the ground (the fall speed stays); push is
    // added to the speed of the head and shoulders so that a body standing on its feet folds.
    void releasePins(float horizontalKeep = 1.0f, const hfe::Vec3* push = 0);
    // Drops only the pulls (strength below 1), with the same speed change; the holding pins stay.
    void releasePulls(float horizontalKeep = 1.0f, const hfe::Vec3* push = 0);
    bool hasPins() const;

    // Shared collision candidates for one constraint solve; cleared by restoreCollidingObjects.
    static std::vector<hfe::world::IObject*> m_objects;

    // Public state consumed directly by templates, soldier lifecycle, and replication.
    /* +0x00 */ bool  m_byte00;                 // ctor 0. [UNRESOLVED] - nothing recovered reads it
    /* +0x04 */ std::vector<Particle> m_particles;   // begin +0x04, end +0x08, cap +0x0C
    /* +0x10 */ RagDollTemplate* m_template;
    /* +0x14 */ Skeleton* m_skeleton;           // not ctor-written; makeInstance stores its argument
    /* +0x18 */ bool  m_forceApplied;           // addForce's one-shot latch
    /* +0x19 */ bool  m_awake;                  // ctor 1 - see the file block
    /* +0x1A */ bool  m_byte1A;                 // not ctor-written. [UNRESOLVED]
    /* +0x1B */ bool  m_byte1B;                 // not ctor-written. [UNRESOLVED]
    /* +0x1C */ hfe::Vec3 m_position;           // the centre at the last update
    /* +0x28 */ hfe::Vec3 m_vec28;              // ctor 0. [UNRESOLVED] - no recovered reader
    /* +0x34 */ float m_sleepTimer;             // wakeUp: rd_sleep; runs down while still
    /* +0x38 */ ParticleCollision m_particleCollision;   // +0x38 strength, +0x3C material
    /* +0x40 */ bool  m_hasCollision;           // addHitImpact sets, getParticleCollision clears
    /* +0x41 */ bool  m_byte41;                 // not ctor-written
    /* +0x42 */ bool  m_byte42;
    /* +0x43 */ bool  m_byte43;
    /* +0x44 */ float m_collisionTimer;         // ctor 2 x criteria2 - the effect debounce
    /* +0x48 */ float m_stepAccumulator;        // frame time not yet stepped (asleep: the poll timer)
    /* +0x4C */ float m_gravityOverTime;        // ctor: the rd_gravityOverTime cvar
    /* +0x50 */ float m_gravityTime;            // ramps 0..m_gravityOverTime
    /* +0x54 */ int   m_updateMode;             // 0 full, 1 no capsule/object collision, 2 (client) skip
    /* +0x58 */ float m_clientTimer;            // readCurrentState: 0.3 s until setIsClient(false)
    /* +0x5C */ bool  m_exited;                 // Soldier::exit sets it; update() then only tracks the centre
    /* +0x5D */ bool  m_isClient;
    /* +0x5E */ bool  m_firstNetState;          // ctor 1; the first readCurrentState snaps positions
    /* +0x5F */ bool  m_settled;                // set the first time a particle hits anything

    // [CHOSEN, not recovered] Not part of the retail layout.
    struct Pin
    {
        int m_particle;                              // index into m_particles
        hfe::WeakPtr<hfe::world::IObject> m_anchor;
        hfe::Vec3 m_local;                           // the held point in the anchor's frame
        bool m_active;                               // false after release; the anchor is still ignored
        float m_strength;                            // 1 holds, below 1 pulls
        float m_slack;                               // free distance around the point (0 = held)
    };
    std::vector<Pin> m_pins;
    float m_neckLength[2];                           // bendNeck: head to hip 1 and hip 6 when bent
    float m_neckEase;                                // 0 = template lengths, 1 = bent lengths
    bool m_neckBent;
    bool m_legsHeld;
    float constraintLength(int a, int b, float length) const;   // particle indices
    void changeSpeed(float horizontalKeep, const hfe::Vec3* push);

    // [CHOSEN, not recovered] SW_SEAT_EXIT: a crew member who dies in a seat without an exit animation
    // is taken out of the vehicle where he sat, inside its collision mesh. For m_ignoreTime seconds
    // of the body's steps the vehicle (any part of m_ignoreObject's root) is left out of the collision.
    hfe::WeakPtr<hfe::world::IObject> m_ignoreObject;
    float m_ignoreTime;
    void ignoreObjectFor(hfe::world::IObject* object, float seconds);

    // [CHOSEN, not recovered] SW_BIRTH_LIFT: how far the body has to move up to be out of the terrain
    // and out of floors that cut through it (0 = it is clear). Call before the first step.
    float depthUnderSurface();
    // Moves the whole body up, position and history, so that no speed appears.
    void liftBy(float height);

    // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified] How often the shoulder limits and legCalm acted.
    int   m_tempArmSwing, m_tempArmTwist, m_tempLegCalm;
    float m_tempArmTwistMax, m_tempLegCalmMax;       // largest twist wanted (degrees), rise removed (m/s)
    // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified] Knee past straight, per leg: the largest (degrees) and when.
    float m_tempHyperMax[2], m_tempHyperAt[2], m_tempKnee2[2];
    int   m_tempHyper5[2];                           // samples with more than 5 degrees past straight
    float signedKneeFlex(int side);                  // [TEMP] degrees, negative = past straight

    // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified] Simulated age and next speed sample of the ragdoll log.
    float m_tempLogAge;
    float m_tempLogNext;

    // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified] What one body did, written as one "corpse" log line.
    // Speeds in m/s over windows of 1/30 s, lengths in m, times in s after death.
    struct TempCorpse
    {
        unsigned int id;
        bool  started, done;
        char  cause[12], weapon[48], muscle[10];
        int   hitBone, maxMode;
        float hitDir[3], blast, death[3];            // death velocity of the soldier
        float start[3], lastAt, nextAt;
        float launch, launchSide, rise, travel, travelMax;
        float limbPeakEarly, limbPeakLate, still, low, contact, sleep;
        int   samples, kneeWrong, kneeFold, hipOut, elbowFold, neckOut, groundChecks, underGround, tooFast, notANumber;
        float depth, firstOffset, firstWorst;
        int   pinned;
        bool  fromNet;                               // took a network state: a joined client's body
        // round 2: the "corpsex" line
        float firstAge;                              // age at the first network state (-1 = none)
        int   stale;                                 // first state over 3 m away: started at an old place
        int   netStates;
        float lastNetAt, netGapMax, netGapSum, netErrMax;   // gaps between states, later state errors
        float handover;                              // age when the body left client mode (-1 = never)
        int   wakeMove, wakeObject;
        float lastWakeAt;
        char  lastWake[8];
        char  forceKind[6];                          // "force" (addForce) or "kick" (addDeathKick)
        int   forceBone, forceSteps, steps;
        float forceLen, forceAge;
        float stepV[10], stepVy[10], stepLast[3];    // mass centre speed of the first 10 steps
        const void* soldier;
        int   attacker, damageType, hitMaterial, groundMaterial;
        char  vehicle[40];
        float hitPlace, collisionHeight, hitPoints, water;
        // round 3: the blastOnce and seatExit fixes
        int   blastOnce;                             // 1 = the blastOnce check ran for this death
        float blastRemoved;                          // speed taken away along the blast (m/s)
        float seatExit;                              // seconds the own vehicle is left out of collision
        int   seatSkips;                             // collision objects dropped for that
        float seatSkipLastAt;                        // body age at the last drop (-1 = none)
    };
    // What the soldier's armor and physics hold at death, besides the hit (round 2).
    struct TempDeathExtra
    {
        const void* soldier;
        int   attacker;                              // 0 none, 1 another player, 2 the soldier's own player
        int   damageType, hitMaterial, groundMaterial;
        const char* vehicle;
        float hitPlace, collisionHeight, hitPoints, water;
        int   blastOnce;
        float blastRemoved, seatExit;
    };
    TempCorpse m_tempCorpse;
    std::vector<hfe::Vec3> m_tempLast;               // particle positions at the last window
    // Called by the soldier with what is known about the death; the cause is named from it.
    void tempLogDeath(const char* weapon, int hitBone, const hfe::Vec3& hitDirection, const hfe::Vec3& blast,
                      bool runOver, bool inVehicle, const hfe::Vec3& velocity, const TempDeathExtra& extra);

    // [CHOSEN, not recovered] The length of the step being solved, and of the last one integrated
    // (0 = none yet). Used by the anatomical limits and the step rescale.
    float m_solveStep;
    float m_lastStep;
    float m_age;                                 // simulated seconds since reset
    unsigned int m_touching;                     // particles with a contact this step, as bits

    // [CHOSEN, not recovered] Step 3: every particle's place in the body frame at death (hips for
    // the legs, shoulders for arms and head), the age of the muscle fade, and false once the death
    // has no muscle (head hit, blast, hung body).
    std::vector<hfe::Vec3> m_startShape;
    float m_muscleAge;
    bool m_muscleOn;
    // SW_MUSCLE_HEAD_ONLY: false when a force on the head is only a placeholder (no hit direction or
    // an unknown hit bone). The soldier sets it before the death force; true otherwise.
    bool m_headHit;

    // [CHOSEN, not recovered] The death model's memory of the hit.
    enum DeathKind { DEATH_NONE, DEATH_TRUNK, DEATH_HEAD, DEATH_ARM, DEATH_LEG, DEATH_LYING };
    DeathKind m_deathKind;
    int m_deathBone;
    float m_deathAge;
    bool m_deathRunning;
    bool m_deathCrouched;
    hfe::Vec3 m_deathDir;                        // horizontal, the way the hit pushes
    hfe::Vec3 m_deathRun;                        // horizontal, the way the soldier moved

private:
    void applyDeathMotion(float step);
    void applyJointDamping(float rate, float step);
    void buckleLeg(int hipBone, const hfe::Vec3& forward, float speed, float step);
    void reachFor(int handBone, const hfe::Vec3& place, float rate, float step);
    void addSpeed(Particle& p, const hfe::Vec3& speed, float step);
    void applyPins();
    // [CHOSEN, not recovered] SW_POSE_FIT, before the first step (see the .cpp).
    void fitStartPose();
    // [CHOSEN, not recovered] SW_LEG_CALM, after the step is solved.
    void applyLegCalm(float step);
    // [CHOSEN, not recovered] Takes away part of every particle's speed relative to the body's mean.
    void dampRelativeMotion(float step);
    void applyLegFriction(float step);
    void applySettle(float step);
    bool useWorldGravity() const;
    void tempLogMotion(float step);                // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    void tempCorpseReset();                        // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    void tempCorpseSample();                       // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    void tempLogPose();                            // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    void tempCorpseEnd(const char* end);           // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    hfe::Vec3 tempMassCentre() const;              // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    void tempCorpseRestart();                      // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    void tempStepSample(float step);               // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    void tempNetState(float error, bool first);    // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]
    void tempWake(const char* reason);             // [TEMP] [RETIRE-WHEN: ragdoll-step1-verified]

    // [CHOSEN, not recovered] Step 2: directional joint limits (see the .cpp). anatomyActive is
    // true when the switch is on and a limit may replace the retail constraints.
    bool anatomyActive(int ragdollSwitch) const;
    bool replacesAngle(int a, int b, int c) const;
    float invMass(const Particle& p) const;
    void limitSegment(Particle& tip, Particle& pivot, Particle& base, const hfe::Vec3& error, float ratio,
                      float rate);
    // A particle outside the trunk is moved by `error`; the trunk, as one rigid body, takes the
    // opposite impulse at the same point. `lever` is the length the rate cap turns about.
    void limitAgainstTrunk(Particle& limb, float lever, const hfe::Vec3& error, float stiffness, float rate);
    void checkHipLimits();
    void checkKneeHinges();
    void checkElbowLimits();
    void checkArmTorso();                            // armTorsoWidth > 0
    void checkShoulderLimits();                      // SW_SHOULDER_LIMITS
    void applyContact(Particle& p, const hfe::Vec3& normal);
    void rescaleSpeeds(float factor);

    // [CHOSEN, not recovered] Step 3.
    bool bodyFrame(hfe::Vec3& right, hfe::Vec3& up, hfe::Vec3& forward, hfe::Vec3& hips,
                   hfe::Vec3& shoulders) const;
    void captureStartShape();
    void applyMuscle(float step);
    void endMuscle(const char* reason);
    bool countsAsHeadHit() const;
    bool replacesDistance(int a, int b) const;
    void checkNeckLimit();
};

} // namespace anim
} // namespace dice

#endif // ANIMATION_BONEANIMATION_RAGDOLL_H
