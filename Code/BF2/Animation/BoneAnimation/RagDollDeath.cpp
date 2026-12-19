// [CHOSEN, not recovered] The death model (openbf2 ragdoll "death model"): what a body does in the first
// second or so after it dies, chosen from where it was hit and how it moved. The solver, the collision and
// the network are those of RagDoll.cpp; this file only adds speeds and soft targets to the particles.
// Nothing here is retail behaviour. Design and sources:
// META notes "physics/ragdoll-overhaul-design"; testbed: Code/Tests/ragdoll_death_sim.py.
#include "RagDoll.h"
#include "RagDollSettings.h"
#include "RagDollTemplate.h"

#include <cmath>
#include <cstring>

namespace dice {
namespace anim {

using hfe::Math::Vec3;

namespace {

Vec3 make(float x, float y, float z)
{
    Vec3 v;
    v.x = x; v.y = y; v.z = z;
    return v;
}
Vec3 add(const Vec3& a, const Vec3& b) { return make(a.x + b.x, a.y + b.y, a.z + b.z); }
Vec3 sub(const Vec3& a, const Vec3& b) { return make(a.x - b.x, a.y - b.y, a.z - b.z); }
Vec3 mul(const Vec3& a, float s) { return make(a.x * s, a.y * s, a.z * s); }
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(const Vec3& a) { return sqrtf(dot(a, a)); }
Vec3 unit(const Vec3& a, const Vec3& otherwise)
{
    const float l = length(a);
    return l > 1e-4f ? mul(a, 1.0f / l) : otherwise;
}
float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
// 0 before `from`, 1 between the ramps, 0 after `to`.
float window(float t, float from, float to, float ramp)
{
    return clamp01((t - from) / ramp) * clamp01((to - t) / ramp);
}

bool isHeadBone(int bone) { return bone == 47; }
bool isArmBone(int bone) { return bone == 16 || bone == 19 || bone == 32 || bone == 34; }
bool isLegHit(int bone) { return bone == 2 || bone == 4 || bone == 7 || bone == 9 || bone == 1 || bone == 6; }

// The last kills a client heard of; a soldier takes its own when it dies.
struct NotedKill { const void* victim; float power; };
NotedKill notedKills[16];
unsigned int nextNotedKill = 0;

} // namespace

namespace ragdoll_death {

float weaponPower(const char* name)
{
    if (!name || !name[0])
        return 1.0f;
    char lower[64];
    size_t n = 0;
    for (; name[n] && n + 1 < sizeof(lower); ++n)
        lower[n] = name[n] >= 'A' && name[n] <= 'Z' ? static_cast<char>(name[n] + 32) : name[n];
    lower[n] = 0;
    // [CHOSEN] Retail weapon names. The first match wins.
    static const struct { const char* part; float power; } kClasses[] = {
        { "kni", 0.3f }, { "sht_", 1.7f }, { "benelli", 1.7f }, { "remington11", 1.7f }, { "saiga", 1.7f },
        { "m82a1", 1.8f }, { "m95", 1.8f }, { "sni_", 1.5f }, { "l96", 1.5f }, { "m24", 1.5f },
        { "dragunov", 1.4f }, { "hmg", 1.8f }, { "mg_", 1.15f }, { "m249", 1.15f }, { "rpk", 1.15f },
        { "pkm", 1.2f }, { "mg36", 1.15f }, { "hk21", 1.2f }, { "pis_", 0.6f }, { "mp5", 0.7f },
        { "mp7", 0.7f }, { "p90", 0.7f }, { "bizon", 0.7f }, { "type85", 0.7f }
    };
    for (size_t i = 0; i < sizeof(kClasses) / sizeof(kClasses[0]); ++i)
        if (std::strstr(lower, kClasses[i].part))
            return kClasses[i].power;
    return 1.0f;
}

void noteKill(const void* victim, float power)
{
    NotedKill& kill = notedKills[nextNotedKill++ % 16u];
    kill.victim = victim;
    kill.power = power;
}

float takeKill(const void* victim)
{
    for (unsigned int back = 1; back <= 16u; ++back)
    {
        NotedKill& kill = notedKills[(nextNotedKill - back) % 16u];
        if (kill.victim == victim)
        {
            kill.victim = 0;
            return kill.power;
        }
    }
    return 0.0f;
}

} // namespace ragdoll_death

bool RagDoll::deathModelOn() const
{
    return ragdoll_settings::enabled(ragdoll_settings::SW_FIXES) && ragdoll_settings::tuning().deathModel > 0.5f;
}

// Adds a speed (m/s) to one particle, in the form the integrator keeps it.
void RagDoll::addSpeed(Particle& p, const Vec3& speed, float step)
{
    const Vec3 move = mul(speed, step);
    p.m_oldPosition = sub(p.m_oldPosition, move);
    p.m_lastMove = add(p.m_lastMove, move);
}

// The killing hit. `direction` is the way the bullet travels.
void RagDoll::startDeath(int bone, const Vec3& direction, float power)
{
    if (m_forceApplied || m_particles.empty())
        return;
    m_forceApplied = true;
    wakeUp();
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();

    const Vec3 flat = make(direction.x, 0.0f, direction.z);
    m_deathDir = unit(flat, make(0.0f, 0.0f, 0.0f));
    const float step = m_solveStep;
    // reset() gives the particles 0.45 of the soldier's speed (retail). A runner keeps all of it.
    Vec3 moved = make(0.0f, 0.0f, 0.0f);
    for (size_t i = 0; i < m_particles.size(); ++i)
        moved = add(moved, sub(m_particles[i].m_position, m_particles[i].m_oldPosition));
    Vec3 run = mul(moved, 1.0f / (0.45f * step * static_cast<float>(m_particles.size())));
    run.y = 0.0f;
    float speed = length(run);
    if (speed > 8.0f)
    {
        run = mul(run, 8.0f / speed);
        speed = 8.0f;
    }
    m_deathRun = unit(run, make(0.0f, 0.0f, 0.0f));
    m_deathRunning = speed > 2.5f;
    m_deathBone = bone;
    m_deathAge = 0.0f;

    Vec3 right, up, forward, hips, shoulders;
    const bool framed = bodyFrame(right, up, forward, hips, shoulders);
    const bool lying = framed && up.y < 0.5f;
    if (lying)
        m_deathKind = DEATH_LYING;
    else if (isHeadBone(bone) && countsAsHeadHit())
        m_deathKind = DEATH_HEAD;
    else if (isLegHit(bone))
        m_deathKind = DEATH_LEG;
    else if (isArmBone(bone))
        m_deathKind = DEATH_ARM;
    else
        m_deathKind = DEATH_TRUNK;
    m_muscleOn = false;                              // the death model holds the body itself

    if (speed > 2.5f)
        for (size_t i = 0; i < m_particles.size(); ++i)
            if (!(m_isClient && m_particles[i].m_netControlled))
                addSpeed(m_particles[i], mul(run, 0.55f), step);
    // The hit part: the struck particle moves most, the particles beside it half of that.
    static const struct { int bone; int next[3]; } kNeighbours[] = {
        { 47, { 15, 31, -1 } }, { 15, { 47, 31, 16 } }, { 31, { 47, 15, 32 } },
        { 1, { 6, 2, -1 } },    { 6, { 1, 7, -1 } },    { 2, { 1, 4, -1 } },
        { 7, { 6, 9, -1 } },    { 16, { 15, 19, -1 } }, { 32, { 31, 34, -1 } },
        { 19, { 16, -1, -1 } }, { 34, { 32, -1, -1 } }, { 4, { 2, -1, -1 } }, { 9, { 7, -1, -1 } }
    };
    const float hit = tune.kickSpeed * power;
    const Vec3 push = unit(direction, m_deathDir);
    if (hit > 0.0f)
    {
        // and the whole body a share of it, more for a heavy hit
        const float share = 0.05f * power * power * (isArmBone(bone) ? 0.4f : 1.0f);
        for (size_t i = 0; i < m_particles.size(); ++i)
            if (!(m_isClient && m_particles[i].m_netControlled))
                addSpeed(m_particles[i], mul(m_deathDir, hit * share), step);
    }
    if (hit > 0.0f)
    {
        for (size_t n = 0; n < sizeof(kNeighbours) / sizeof(kNeighbours[0]); ++n)
        {
            if (kNeighbours[n].bone != bone)
                continue;
            for (int j = -1; j < 3; ++j)
            {
                const int target = j < 0 ? bone : kNeighbours[n].next[j];
                const int index = target < 0 ? -1 : m_template->findParticleIndex(target);
                if (index < 0 || (m_isClient && m_particles[index].m_netControlled))
                    continue;
                addSpeed(m_particles[index], mul(push, hit * (j < 0 ? 1.0f : 0.4f)), step);
            }
        }
    }

    // A crouched body has nothing left to buckle and folds down on its own legs: topple the trunk.
    const int hipIndex = m_template->findParticleIndex(1);
    const int ankleIndex = m_template->findParticleIndex(4);
    const bool crouched = framed && !lying && hipIndex >= 0 && ankleIndex >= 0
                          && m_particles[hipIndex].m_position.y - m_particles[ankleIndex].m_position.y < 0.65f;
    m_deathCrouched = crouched;
    if (crouched)
    {
        const Vec3 ahead = unit(make(forward.x, 0.0f, forward.z), forward);
        const Vec3 topple = unit(add(m_deathDir, mul(right, bone == 31 || bone == 6 || bone == 7 ? -0.6f : 0.6f)), ahead);
        static const int trunk[] = { 15, 31, 47 };
        for (int i = 0; i < 3; ++i)
        {
            const int index = m_template->findParticleIndex(trunk[i]);
            if (index >= 0 && !(m_isClient && m_particles[index].m_netControlled))
                addSpeed(m_particles[index], mul(topple, 1.3f), step);
        }
    }

    // A runner whose legs stop: the feet stay behind and the trunk keeps going.
    if (m_deathRunning && (m_deathKind == DEATH_LEG || m_deathKind == DEATH_TRUNK))
    {
        static const int trunk[] = { 15, 31, 47 };
        for (int i = 0; i < 3; ++i)
        {
            const int index = m_template->findParticleIndex(trunk[i]);
            if (index >= 0 && !(m_isClient && m_particles[index].m_netControlled))
                addSpeed(m_particles[index], mul(m_deathRun, 0.8f), step);
        }
        for (size_t i = 0; i < m_particles.size(); ++i)
        {
            Particle& p = m_particles[i];
            const bool struck = m_deathKind == DEATH_LEG && (p.m_bone == bone + 2 || p.m_bone == bone + 3);
            if ((p.m_bone == 4 || p.m_bone == 9 || struck) && !(m_isClient && p.m_netControlled))
                addSpeed(p, mul(m_deathRun, struck ? -0.55f * speed : -0.3f * speed), step);
        }
    }
}

// The knee gives: it moves forward and the hip down and back, so the leg folds under the body.
void RagDoll::buckleLeg(int hipBone, const Vec3& forward, float speed, float step)
{
    const int hip = m_template->findParticleIndex(hipBone);
    const int knee = m_template->findParticleIndex(hipBone + 1);
    if (hip < 0 || knee < 0)
        return;
    addSpeed(m_particles[knee], mul(forward, speed), step);
    if (!(m_isClient && m_particles[hip].m_netControlled))
        addSpeed(m_particles[hip], add(mul(forward, -0.4f * speed), make(0.0f, -0.3f * speed, 0.0f)), step);
}

// Pulls a hand toward a place, a share per step, without giving it speed beyond that move.
void RagDoll::reachFor(int handBone, const Vec3& place, float rate, float step)
{
    const int index = m_template->findParticleIndex(handBone);
    if (index < 0)
        return;
    Particle& hand = m_particles[index];
    Vec3 move = mul(sub(place, hand.m_position), 1.0f - expf(-rate * step));
    const float most = 4.0f * step;                  // a hand moves at no more than 4 m/s
    const float far = length(move);
    if (far > most)
        move = mul(move, most / far);
    hand.m_position = add(hand.m_position, move);
    hand.m_oldPosition = add(hand.m_oldPosition, mul(move, 0.8f));
}

// Joint friction: a particle loses part of its speed relative to the particle it hangs from. A swinging
// limb comes to rest while the fall of the body as a whole is not slowed.
void RagDoll::applyJointDamping(float rate, float step)
{
    static const int links[][2] = { { 2, 1 }, { 4, 2 }, { 7, 6 }, { 9, 7 }, { 16, 15 }, { 19, 16 },
                                    { 32, 31 }, { 34, 32 }, { 47, 15 }, { 47, 31 } };
    const float k = 1.0f - expf(-rate * step);
    for (size_t l = 0; l < sizeof(links) / sizeof(links[0]); ++l)
    {
        const int child = m_template->findParticleIndex(links[l][0]);
        const int parent = m_template->findParticleIndex(links[l][1]);
        if (child < 0 || parent < 0)
            continue;
        Particle& c = m_particles[child];
        Particle& p = m_particles[parent];
        const Vec3 relative = sub(sub(c.m_position, c.m_oldPosition), sub(p.m_position, p.m_oldPosition));
        const float wc = 1.0f / c.m_mass;
        const float wp = m_isClient && p.m_netControlled ? 0.0f : 1.0f / p.m_mass;
        if (m_isClient && c.m_netControlled)
            continue;
        const Vec3 change = mul(relative, k / (wc + wp));
        c.m_oldPosition = add(c.m_oldPosition, mul(change, wc));
        c.m_lastMove = sub(c.m_lastMove, mul(change, wc));
        p.m_oldPosition = sub(p.m_oldPosition, mul(change, wp));
        p.m_lastMove = add(p.m_lastMove, mul(change, wp));
    }
}

// One step of the death: called before the constraints are solved.
void RagDoll::applyDeathMotion(float step)
{
    if (hasPins() || m_deathKind == DEATH_NONE || step <= 0.0f)
        return;
    const ragdoll_settings::Tuning& tune = ragdoll_settings::tuning();
    const float t = m_deathAge;
    m_deathAge += step;

    Vec3 right, up, forward, hips, shoulders;
    if (!bodyFrame(right, up, forward, hips, shoulders))
        return;
    const bool down = up.y < 0.5f;                   // the trunk lies

    int touching = 0;
    for (unsigned int bits = m_touching; bits; bits &= bits - 1)
        ++touching;
    applyJointDamping(down && touching >= 3 ? tune.jointDampingDown : tune.jointDamping, step);

    // Lower legs that flip up after the trunk has landed lose that speed: limp legs do not kick.
    if (down && touching >= 2 && tune.legKickDamping > 0.0f)
    {
        static const int legs[4] = { 2, 4, 7, 9 };
        const float keep = expf(-tune.legKickDamping * step);
        for (int i = 0; i < 4; ++i)
        {
            const int index = m_template->findParticleIndex(legs[i]);
            if (index < 0 || (m_isClient && m_particles[index].m_netControlled))
                continue;
            Particle& p = m_particles[index];
            const float rising = p.m_position.y - p.m_oldPosition.y;
            if (rising > 0.0f && p.m_position.y > hips.y + 0.05f)
                p.m_oldPosition.y += rising * (1.0f - keep);
            // A thigh that stands up from a lying trunk balances there: tip it back toward the feet.
            if ((legs[i] == 2 || legs[i] == 7) && p.m_position.y > hips.y + 0.2f)
            {
                const Vec3 feetward = unit(make(-up.x, 0.0f, -up.z), make(0.0f, 0.0f, 0.0f));
                addSpeed(p, mul(add(mul(feetward, 8.0f), make(0.0f, -4.0f, 0.0f)), step), step);
            }
        }
    }

    // A lying body and a head shot get no motion of their own: they are limp.
    const float time = tune.deathTime;
    if (m_deathKind == DEATH_LYING || time <= 0.0f || t >= time)
        return;

    Vec3 ahead = make(forward.x, 0.0f, forward.z);
    ahead = unit(ahead, forward);
    // Where the body will go: with the hit, and with the run.
    const Vec3 fall = unit(add(m_deathDir, mul(m_deathRun, m_deathRunning ? 1.5f : 0.0f)), ahead);
    const float frontal = dot(fall, ahead);          // 1 = falls on its face

    // The legs give way first.
    if (t < tune.buckleTime && !down && !m_deathCrouched)
    {
        const float give = tune.buckleSpeed * step / tune.buckleTime;
        float left = 1.0f, rightLeg = 1.0f;
        if (m_deathKind == DEATH_LEG)
        {
            const bool first = m_deathBone == 1 || m_deathBone == 2 || m_deathBone == 4;
            left = first ? 1.8f : 0.3f;
            rightLeg = first ? 0.3f : 1.8f;
        }
        buckleLeg(1, ahead, give * left, step);
        buckleLeg(6, ahead, give * rightLeg, step);
    }

    if (m_deathKind == DEATH_HEAD)
        return;                                      // nobody protects the fall

    const float strength = tune.armStrength * window(t, 0.08f, time, 0.15f);
    if (strength <= 0.0f)
        return;
    static const int shoulderBones[2] = { 15, 31 };
    for (int side = 0; side < 2; ++side)
    {
        const int shoulderIndex = m_template->findParticleIndex(shoulderBones[side]);
        if (shoulderIndex < 0)
            continue;
        const Vec3 shoulder = m_particles[shoulderIndex].m_position;
        const Vec3 outward = mul(right, side == 0 ? 1.0f : -1.0f);
        const int hand = side == 0 ? 19 : 34;
        // the arm that was hit is flung and does not reach
        if (m_deathKind == DEATH_ARM && (side == 0) == (m_deathBone == 16 || m_deathBone == 19))
            continue;
        Vec3 place;
        if (m_deathKind == DEATH_TRUNK && t < 0.25f && !m_deathRunning)
        {
            // first the hands go to the wound
            place = add(mul(add(shoulders, hips), 0.5f), add(mul(ahead, 0.18f), mul(outward, 0.08f)));
            place = add(place, mul(up, 0.12f));
        }
        else if (frontal > -0.3f)
        {
            // falling forward or to a side: hands out to meet the ground
            place = add(shoulder, mul(fall, 0.38f));
            place = add(place, mul(outward, 0.15f));
            place.y -= 0.30f;
        }
        else
        {
            // falling backward: the arms go out to the sides and a little back
            place = add(shoulder, mul(outward, 0.45f));
            place = add(place, mul(fall, 0.10f));
            place.y -= 0.20f;
        }
        reachFor(hand, place, strength, step);
    }

    // The head is held by the neck for a moment.
    const int head = m_template->findParticleIndex(47);
    if (head >= 0)
    {
        const Vec3 upright = add(shoulders, mul(up, 0.21f));
        reachFor(47, upright, tune.armStrength * window(t, 0.0f, 0.6f * time, 0.1f), step);
    }
}

} // namespace anim
} // namespace dice
