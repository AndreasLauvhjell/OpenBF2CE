// [CHOSEN, not recovered] Switches and tuning values of the OpenBF2 ragdoll changes. No retail image
// has them.
//
// Switches (on/off): console openbf2.ragdoll.* in the client and openbf2.sv.ragdoll.* on a dedicated
// server (Game/Main/OpenBF2Console.cpp). An OpenBF2 server sends its switches to OpenBF2 clients
// (MSG_RAGDOLL_SETTINGS), which then use them instead of their own, because both sides simulate the
// body. With "fixes" off the ragdoll behaves as before these changes.
//
// Tuning values (angles, masses, speeds): ragDoll.openbf2* commands, meant for a .con in the mod's
// server archive next to ragDollInit.con. Server and client read the same mod data.

#ifndef ANIMATION_BONEANIMATION_RAGDOLLSETTINGS_H
#define ANIMATION_BONEANIMATION_RAGDOLLSETTINGS_H

namespace dice {
namespace anim {
namespace ragdoll_settings {

/// Bit numbers of the switches. They are on the wire (RagdollSettingsMessage): add at the end only.
enum Switch
{
    SW_FIXES = 0,        // master: everything below
    SW_STEP1,            // group: calm start
    SW_STEP2,            // group: anatomy
    // step 1
    SW_LEG_NUDGE,        // scale the retail leg corrections by the step ratio squared off 30 Hz
    SW_FIRST_SNAP,       // client only: move the whole body on the first network state
    SW_DEATH_KICK,       // a killing hit as a set speed change
    SW_DAMPING,          // damping of the limbs' speed relative to the body
    // step 2
    SW_KNEE_HINGE,       // knees bend one way, within a range
    SW_ELBOW_LIMIT,      // elbows have a bend range
    SW_HIP_LIMITS,       // hips have flexion, extension and spread limits
    SW_MASSES,           // heavier trunk, lighter limbs
    SW_CONTACT_FRICTION, // a contact removes the stored speed into the surface
    SW_SLEEP_FIX,        // the sleep threshold is a speed, not a distance per call
    SW_STEP_RESCALE,     // keep speeds when the step length changes
    // step 3
    SW_STEP3,            // group: guided death
    SW_MUSCLE,           // the pose at death is held with a strength that fades out
    SW_NECK,             // the head nods about the shoulders, within a range
    // fixes outside the steps (master switch only)
    SW_BLAST_ONCE,       // a blast's push on the living soldier is not given to the body a second time
    SW_SEAT_EXIT,        // a crew body does not collide with its own vehicle at first
    SW_MUSCLE_HEAD_ONLY, // only a real head hit ends the muscle, not the head used as a placeholder
    SW_SPEED_GUARD,      // a position jump is not taken as the body's start speed
    SW_BIRTH_LIFT,       // a body that starts inside the ground or a floor is moved up first
    SW_LEG_CALM,         // a lying body's knees and ankles may not shoot up from the hips
    SW_BIRTH_POSE,       // the body starts from the soldier's pose at death, not a stale one
    SW_HIP_TIGHT,        // narrower hip ranges, reached shortly after death
    SW_LEG_FRICTION,     // the hips and knees resist movement against the trunk
    SW_LEG_ROLL,         // the drawn leg keeps its knee forward when it is nearly straight
    SW_WORLD_GRAVITY,    // the world's gravity instead of the ragdoll's own, which is twice as strong
    SW_SETTLE,           // a lying body that moves slowly is brought to rest
    SW_OWN_POSE,         // the own body starts in the pose from before man-down forced prone
    SW_POSE_FIT,         // the start pose is fitted to the joints and the ground without giving speed
    SW_SHOULDER_LIMITS,  // the upper arm has a swing range and the shoulder a twist range (the drawn arm roll is always held)
    SW_COUNT
};

const unsigned int kAllSwitches = 0xffffffffu >> (32 - SW_COUNT);
/// Every switch starts on, step 3 included (owner decision 2026-12-08), except two (owner decision
/// 2026-12-15, after flett 19): legFriction, under which the knees ended folded, and shoulderLimits,
/// whose twist limit corrects the arms without coming to rest.
const unsigned int kDefaultSwitches = kAllSwitches & ~((1u << SW_LEG_FRICTION) | (1u << SW_SHOULDER_LIMITS));

/// Tuning values. Angles in degrees, rates in degrees per second, masses in the units of
/// ragDoll.addParticle (only their ratios matter).
struct Tuning
{
    float kickSpeed;        // m/s of the hit particle at rd_hitForce 9000; neighbours half
    float damping;          // 1/s
    float kneeFlex;         // largest knee bend
    float kneeHyper;        // bend allowed past straight
    float kneeSide;         // shin angle allowed out of the bend plane
    float elbowFlex;        // largest elbow bend
    float hipFlex;          // thigh forward
    float hipExtension;     // thigh backward
    float hipOut;           // thigh away from the other leg
    float hipIn;            // thigh toward and across the other leg
    float hipStiffness;     // share of a hip error removed per 1/90 s, 0..1
    float kneeRate;         // fastest correction of a knee error
    float deathKneeRate;    // ceiling of the knee correction under the death model, degrees per second
    float kneeGroundRate;   // the same while the body touches the ground, if larger
    float deathModel;       // 1 = the death model (RagDollDeath.cpp) with its own limits, 0 = old
    float deathTime;        // seconds during which the dying body still acts
    float buckleSpeed;      // speed the knees give way with, m/s
    float buckleTime;       // over how many seconds
    float armStrength;      // how fast the hands move to the wound or the ground, per second
    float jointDamping;     // joint friction while falling, per second
    float legKickDamping;   // per second, on lower legs that rise above a lying trunk (0 = off)
    float jointDampingDown; // the same once the body lies
    float kneeLie;          // largest knee bend of a lying body's raised leg, kneeFlex or more = off
    float kneeLieTime;      // seconds over which the bound comes down from kneeFlex
    float kneeMin;          // smallest knee bend of a dead body (retail: about 30), 0 = may be straight
    float kneeMinTime;      // seconds from death until kneeMin is full
    float elbowRate;        // fastest correction of an elbow error
    float hipRate;          // fastest correction of a hip error
    int   limitPasses;      // extra limit + distance passes per constraint round
    float contactFriction;  // share of the stored speed along a surface that a contact removes
    float mass[64];         // by bone id; 0 = keep the ragDoll.addParticle mass
    float muscleTime;       // seconds from death until the muscle strength is gone
    float muscleRate;       // 1/s, how hard the death pose is held at full strength
    float muscleLegShare;   // strength of the legs, as a share of the arms and head
    float neckForward;      // chin toward the chest, from head in line with the body
    float neckBack;         // head thrown back
    float neckStiffness;    // share of a neck error removed per 1/90 s, 0..1
    float neckRate;         // fastest correction of a neck error
    float seatExitTime;     // seconds a crew body ignores its own vehicle (SW_SEAT_EXIT)
    float legCalmSpeed;     // m/s a knee or ankle may rise faster than its hip (SW_LEG_CALM)
    float shoulderBack;     // upper arm behind the trunk (SW_SHOULDER_LIMITS)
    float shoulderAcross;   // upper arm across the chest (SW_SHOULDER_LIMITS)
    float armTorsoWidth;    // half width of the trunk the arms stay out of, metres; 0 = off (all 32 switch bits are taken)
    float armTorsoDepth;    // half depth of the same, metres
    float shoulderTwist;    // twist to each side of the middle position (SW_SHOULDER_LIMITS)
    float hipTightTime;     // seconds over which the three values below take over (SW_HIP_TIGHT)
    float hipTightFlex;     // hipFlex, if smaller
    float hipTightOut;      // hipOut, if smaller
    float hipTightIn;       // hipIn, if smaller
    float legFriction;      // 1/s, how fast a hip or knee loses its speed (SW_LEG_FRICTION)
    float hipTightRate;     // hipRate, if smaller (SW_HIP_TIGHT)
    float worldGravity;     // m/s^2 downward (SW_WORLD_GRAVITY)
    float gravityRamp;      // longest time from death to full gravity (SW_WORLD_GRAVITY)
    float settleRate;       // 1/s, how fast a slow lying body stops (SW_SETTLE)
};

inline Tuning makeDefaultTuning()
{
    Tuning t = Tuning();
    t.kickSpeed = 3.0f;
    t.damping = 2.74f;
    t.kneeFlex = 140.0f;
    t.kneeHyper = 0.0f;               // was 2: flett 22 showed knees 5-20 degrees past straight
    t.kneeSide = 20.0f;
    t.elbowFlex = 145.0f;
    t.hipFlex = 120.0f;
    t.hipExtension = 20.0f;
    t.hipOut = 45.0f;
    t.hipIn = 30.0f;
    t.hipStiffness = 0.5f;
    t.kneeRate = 360.0f;
    t.kneeMin = 30.0f;                // retail: ragDollConstraints.inc 1 2 4 -150 is a largest angle of 150
    t.kneeMinTime = 0.5f;             // a body that dies with straight legs is not kicked
    t.kneeGroundRate = 1440.0f;
    t.deathKneeRate = 720.0f;
    t.deathModel = 1.0f;
    t.deathTime = 0.9f;
    t.buckleSpeed = 1.6f;
    t.buckleTime = 0.2f;
    t.armStrength = 9.0f;
    t.jointDamping = 8.0f;
    t.jointDampingDown = 9.0f;
    t.legKickDamping = 20.0f;
    t.kneeLie = 60.0f;                // knees or feet left in the air on the back or face down
    t.kneeLieTime = 1.0f;             // about 80 degrees per second: seen to sink, not to jump       // the ground and the distance limits undo a slow correction
    t.elbowRate = 360.0f;
    t.hipRate = 1440.0f;
    t.limitPasses = 1;
    t.contactFriction = 0.5f;
    t.muscleTime = 0.35f;
    t.muscleRate = 12.0f;
    t.muscleLegShare = 0.0f;          // held legs made the body fall like a plank in the model
    t.neckForward = 50.0f;
    t.neckBack = 40.0f;
    t.neckStiffness = 0.5f;
    t.neckRate = 720.0f;
    t.seatExitTime = 0.2f;
    t.legCalmSpeed = 1.5f;
    t.shoulderBack = 60.0f;
    t.shoulderAcross = 45.0f;
    t.armTorsoWidth = 0.07f;          // the shoulders sit 0.075 from the spine line, the hips 0.105
    t.armTorsoDepth = 0.10f;
    t.shoulderTwist = 90.0f;          // 180 degrees from end to end, as a human shoulder
    t.hipTightTime = 0.8f;
    t.hipTightFlex = 80.0f;            // below 90: gravity brings a thigh at the stop back down
    t.hipTightOut = 30.0f;
    t.hipTightIn = 10.0f;
    t.legFriction = 6.0f;
    t.hipTightRate = 360.0f;
    t.worldGravity = 14.73f;          // BasicPhysicsSystem's default
    t.gravityRamp = 0.2f;
    t.settleRate = 4.0f;
    // Trunk heavy, limbs light, no pair further apart than 4:1 (retail has the hips and shoulders
    // at half the mass of the hands).
    t.mass[1] = t.mass[6] = 3.2f;     // hips
    t.mass[15] = t.mass[31] = 2.6f;   // shoulders
    t.mass[2] = t.mass[7] = 2.0f;     // knees
    t.mass[4] = t.mass[9] = 1.1f;     // ankles
    t.mass[16] = t.mass[32] = 0.9f;   // elbows
    t.mass[19] = t.mass[34] = 0.8f;   // hands
    t.mass[47] = 1.6f;                // head
    return t;
}

inline Tuning& tuning()
{
    static Tuning value = makeDefaultTuning();
    return value;
}

/// This process's own switches (kDefaultSwitches until set).
inline unsigned int& localMask()
{
    static unsigned int value = kDefaultSwitches;
    return value;
}

/// The switches an OpenBF2 server sent, valid while hasServerMask().
inline unsigned int& serverMask()
{
    static unsigned int value = kDefaultSwitches;
    return value;
}

inline bool& hasServerMask()
{
    static bool value = false;
    return value;
}

inline void setServerMask(unsigned int mask)
{
    serverMask() = mask & kAllSwitches;
    hasServerMask() = true;
}

inline void forgetServerMask() { hasServerMask() = false; }

/// The switch as set, without its master and group.
inline bool local(Switch s) { return (localMask() & (1u << s)) != 0; }

inline void setLocal(Switch s, bool on)
{
    if (on)
        localMask() |= 1u << s;
    else
        localMask() &= ~(1u << s);
}

/// The name of every switch, as typed in ragDoll.openbf2Switch (same order as Switch).
inline const char* const* switchNames()
{
    static const char* const names[SW_COUNT] = {
        "fixes", "step1", "step2", "legNudge", "firstSnap", "deathKick", "damping", "kneeHinge", "elbowLimit",
        "hipLimits", "masses", "contactFriction", "sleepFix", "stepRescale", "step3", "muscle", "neck",
        "blastOnce", "seatExit", "muscleHeadOnly", "speedGuard", "birthLift", "legCalm", "birthPose", "hipTight",
        "legFriction", "legRoll", "worldGravity", "settle", "ownPose", "poseFit", "shoulderLimits" };
    return names;
}

/// Sets the switch with this name; false if there is none.
inline bool setLocalByName(const char* name, bool on)
{
    for (int s = 0; s < SW_COUNT; ++s)
    {
        const char* n = switchNames()[s];
        const char* a = n;
        const char* b = name;
        while (*a && *b && (*a | 0x20) == (*b | 0x20)) { ++a; ++b; }
        if (!*a && !*b)
        {
            setLocal(static_cast<Switch>(s), on);
            return true;
        }
    }
    return false;
}

/// The switch, its step group and the master are all on in this mask.
inline bool maskEnables(unsigned int mask, Switch s)
{
    if (!(mask & (1u << SW_FIXES)))
        return false;
    if (s >= SW_LEG_NUDGE && s <= SW_DAMPING && !(mask & (1u << SW_STEP1)))
        return false;
    if (s >= SW_KNEE_HINGE && s <= SW_STEP_RESCALE && !(mask & (1u << SW_STEP2)))
        return false;
    if (s >= SW_MUSCLE && s <= SW_NECK && !(mask & (1u << SW_STEP3)))
        return false;
    return (mask & (1u << s)) != 0;
}

/// What the simulation uses: the server's switches when a server sent them, else the local ones.
/// The first-state snap is a client matter: the local switch counts, and a server can still turn it
/// off with its master or step 1 switch.
inline bool enabled(Switch s)
{
    if (s == SW_FIRST_SNAP)
        return maskEnables(localMask(), s) && (!hasServerMask() || maskEnables(serverMask(), s));
    return maskEnables(hasServerMask() ? serverMask() : localMask(), s);
}

/// All switches in effect, as bits (for the log).
inline unsigned int enabledMask()
{
    unsigned int mask = 0;
    for (int s = SW_LEG_NUDGE; s < SW_COUNT; ++s)
        if (enabled(static_cast<Switch>(s)))
            mask |= 1u << s;
    return mask;
}

inline float clamped(float value, float low, float high)
{
    return value > low ? (value < high ? value : high) : low;   // NaN gives low
}

inline void setKickSpeed(float v)       { tuning().kickSpeed = clamped(v, 0.0f, 50.0f); }
inline void setDamping(float v)         { tuning().damping = clamped(v, 0.0f, 50.0f); }
inline void setKneeLimits(float flex, float hyper, float side)
{
    tuning().kneeFlex = clamped(flex, 30.0f, 160.0f);
    tuning().kneeHyper = clamped(hyper, 0.0f, 45.0f);
    tuning().kneeSide = clamped(side, 0.0f, 89.0f);
}
inline void setElbowLimit(float flex)   { tuning().elbowFlex = clamped(flex, 30.0f, 165.0f); }
inline void setHipLimits(float flex, float extension, float out, float in)
{
    tuning().hipFlex = clamped(flex, 30.0f, 160.0f);
    tuning().hipExtension = clamped(extension, 0.0f, 90.0f);
    tuning().hipOut = clamped(out, 0.0f, 89.0f);
    tuning().hipIn = clamped(in, 0.0f, 89.0f);
}
inline void setHipStiffness(float v)    { tuning().hipStiffness = clamped(v, 0.0f, 1.0f); }
inline void setLimitRates(float knee, float elbow, float hip)
{
    tuning().kneeRate = clamped(knee, 0.0f, 100000.0f);
    tuning().elbowRate = clamped(elbow, 0.0f, 100000.0f);
    tuning().hipRate = clamped(hip, 0.0f, 100000.0f);
}
inline void setKneeMin(float bend, float time)
{
    tuning().kneeMin = clamped(bend, 0.0f, 90.0f);
    tuning().kneeMinTime = clamped(time, 0.0f, 5.0f);
}
inline void setDeathModel(float on) { tuning().deathModel = clamped(on, 0.0f, 1.0f); }
inline void setDeathMotion(float time, float buckle, float arms)
{
    tuning().deathTime = clamped(time, 0.0f, 5.0f);
    tuning().buckleSpeed = clamped(buckle, 0.0f, 6.0f);
    tuning().armStrength = clamped(arms, 0.0f, 40.0f);
}
inline void setJointDamping(float falling, float down)
{
    tuning().jointDamping = clamped(falling, 0.0f, 50.0f);
    tuning().jointDampingDown = clamped(down, 0.0f, 50.0f);
}
inline void setLegKickDamping(float rate) { tuning().legKickDamping = clamped(rate, 0.0f, 100.0f); }
inline void setKneeLie(float bend, float time)
{
    tuning().kneeLie = clamped(bend, 30.0f, 160.0f);
    tuning().kneeLieTime = clamped(time, 0.1f, 5.0f);
}
inline void setDeathKneeRate(float rate) { tuning().deathKneeRate = clamped(rate, 0.0f, 100000.0f); }
inline void setKneeGroundRate(float rate) { tuning().kneeGroundRate = clamped(rate, 0.0f, 100000.0f); }
inline void setLimitPasses(int n)       { tuning().limitPasses = n > 0 ? (n < 8 ? n : 8) : 0; }
inline void setContactFriction(float v) { tuning().contactFriction = clamped(v, 0.0f, 1.0f); }
inline void setMuscle(float time, float rate, float legShare)
{
    tuning().muscleTime = clamped(time, 0.0f, 5.0f);
    tuning().muscleRate = clamped(rate, 0.0f, 200.0f);
    tuning().muscleLegShare = clamped(legShare, 0.0f, 1.0f);
}
inline void setNeckLimits(float forward, float back, float stiffness, float rate)
{
    tuning().neckForward = clamped(forward, 0.0f, 120.0f);
    tuning().neckBack = clamped(back, 0.0f, 120.0f);
    tuning().neckStiffness = clamped(stiffness, 0.0f, 1.0f);
    tuning().neckRate = clamped(rate, 0.0f, 100000.0f);
}
inline void setSeatExit(float seconds)
{
    tuning().seatExitTime = clamped(seconds, 0.0f, 2.0f);
}
inline void setLegCalm(float speed)     { tuning().legCalmSpeed = clamped(speed, 0.0f, 100.0f); }
/// width 0 turns the arm-trunk collision off; it is not a switch because the 32-bit switch word on the wire is full.
inline void setArmTorso(float width, float depth)
{
    tuning().armTorsoWidth = clamped(width, 0.0f, 0.3f);
    tuning().armTorsoDepth = clamped(depth, 0.02f, 0.3f);
}
inline void setShoulderLimits(float back, float across, float twist)
{
    tuning().shoulderBack = clamped(back, 0.0f, 90.0f);
    tuning().shoulderAcross = clamped(across, 0.0f, 90.0f);
    tuning().shoulderTwist = clamped(twist, 10.0f, 180.0f);
}
inline void setHipTight(float time, float flex, float out, float in)
{
    tuning().hipTightTime = clamped(time, 0.0f, 30.0f);
    tuning().hipTightFlex = clamped(flex, 30.0f, 160.0f);
    tuning().hipTightOut = clamped(out, 0.0f, 89.0f);
    tuning().hipTightIn = clamped(in, 0.0f, 89.0f);
}
inline void setLegFriction(float rate) { tuning().legFriction = clamped(rate, 0.0f, 100.0f); }
inline void setHipTightRate(float rate) { tuning().hipTightRate = clamped(rate, 0.0f, 100000.0f); }
inline void setWorldGravity(float gravity, float ramp)
{
    tuning().worldGravity = clamped(gravity, 1.0f, 100.0f);
    tuning().gravityRamp = clamped(ramp, 0.0f, 5.0f);
}
inline void setSettle(float rate) { tuning().settleRate = clamped(rate, 0.0f, 100.0f); }
inline void setMass(int bone, float v)
{
    if (bone >= 0 && bone < 64)
        tuning().mass[bone] = v > 0.0f ? clamped(v, 0.05f, 100.0f) : 0.0f;
}

} // namespace ragdoll_settings
} // namespace anim
} // namespace dice

#endif // ANIMATION_BONEANIMATION_RAGDOLLSETTINGS_H
