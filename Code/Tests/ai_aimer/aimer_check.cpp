// [TEMP] [CHOSEN, not recovered] Aimer::getFiringDirection (libaidll.so ELF 0x1C7C40) against a
// model written from the instruction listing with x87 instruction operators. The model shares only
// the two callees (getPredictedTargetPosition 0x1C8770, getPredictedImpactPosition 0x1C75D0) and
// the fixed maths-library values. getImpactTime (0x1C74C0), reached with drag, is modelled too.
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/Aimer.h"
#include "../../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/Platform/X87Compat.h"
#include "../ai_instruction_number.h"
#include <cmath>
#include <cfenv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#if DEDICATED && !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__)) && !defined(BF2X87_SOFT_EXTENDED)
// The engine side of the timer interface (not part of the AI image's sources).
dice::hfe::ai::IBFTimer::IBFTimer() {}
dice::hfe::ai::IBFTimer::~IBFTimer() {}
using namespace dice::hfe;
using namespace dice::hfe::ai;
namespace {
using ld = ai_fixture::InstructionNumber;
struct Timer : IBFTimer
{
    mutable unsigned increases = 0;
    double getGameTime() const override { return 0; }
    double getTimeIncrease() const override { ++increases; return 0.05; }
    UpdateTimeScalar getUpdateTime() const override { return 0; }
    double getWallClockTime() const override { return 0; }
    void setPause(bool) override {}
    bool getPause() override { return false; }
    void reset() override {}
};
ld binary80(bf2x87::transcendental::Ext x)
{ long double r = 0; std::memcpy(&r, &x.sig, 8); std::memcpy(reinterpret_cast<unsigned char*>(&r) + 8, &x.se, 2); return r; }
ld sine(float a) { return binary80(bf2x87::libraryResult(bf2x87::transcendental::Op::ScalarSin, a)); }
ld cosine(float a) { return binary80(bf2x87::libraryResult(bf2x87::transcendental::Op::ScalarCos, a)); }
ld fsqrt(ld x) { long double value=x,r; __asm__ volatile("fsqrt" : "=t"(r) : "0"(value)); return r; }
ld root(ld x) { const ld r = fsqrt(x); return r != r ? (ld)::sqrtf((float)x) : r; }   // FSQRT, SQRTF on unordered
bool above(ld a, ld b) { return a == a && b == b && a > b; }                       // FUCOMI + JA
// 1C74C0..1C75C3: only dt is stored; the loop state stays wide and is returned live.
ld impactTime(const Aimer& a, float distance, float speed)
{
    const bool quadratic = above(speed, 200.0L);
    const float dt = (float)0.05;
    ld left = distance, time = 0.0L, v = speed;
    while (above(left, 0.0L)) {
        ld term = quadratic ? (ld)(v * v) : (ld)v;
        ld loss = term * (ld)a.m_drag; loss = loss * (ld)dt;
        ld next = v - loss;
        if (above(0.0L, next)) next = 0.0L;
        ld step = v + next; step = step * 0.5L; step = step * (ld)dt;
        ld scaled = 1000.0L * step;
        if ((step == step && 0.0L >= step) || above(left, scaled)) return 1000.0L;
        if (above(step, left)) { ld part = left / step; part = part * (ld)dt; time = time + part; }
        else time = time + (ld)dt;
        left = left - step;
        v = next;
    }
    return time;
}
// 001C75D0..001C796E: model the integrator's float drag increments and live trapezoids.
Vec3 predictedImpact(const Aimer& a, Vec3 velocity, float time)
{
    ld sx = (ld)velocity.x * velocity.x, sy = (ld)velocity.y * velocity.y;
    ld sz = (ld)velocity.z * velocity.z;
    ld sum = sx + sy; sum = sum + sz;
    const ld initial = root(sum);
    Vec3 result = {0, 0, 0};
    if (initial == 0) return result;
    const bool quadratic = above(initial, 200.0L);
    volatile double timerResult = 0.05;
    float dt = static_cast<float>(timerResult);
    while (above(time, 0.0L)) {
        if (above(dt, time)) dt = time;
        float loss[3] = {0, 0, 0};
        const float v[3] = {velocity.x, velocity.y, velocity.z};
        if (a.m_drag != 0) {
            ld magnitude = 1;
            if (quadratic) {
                ld x = (ld)v[0] * v[0], y = (ld)v[1] * v[1], z = (ld)v[2] * v[2];
                ld s = x + y; s = s + z;
                magnitude = root(s);
            }
            for (unsigned lane = 0; lane < 3; ++lane) {
                ld drag = v[lane];
                if (quadratic) drag = lane == 2 ? magnitude * drag : drag * magnitude;
                drag = drag * (ld)a.m_drag; drag = drag * (ld)dt;
                loss[lane] = (float)drag; // 001C7794..001C779E
            }
        }
        float* output[] = {&result.x, &result.y, &result.z};
        float* nextVelocity[] = {&velocity.x, &velocity.y, &velocity.z};
        for (unsigned lane = 0; lane < 3; ++lane) {
            ld next = (ld)v[lane] - loss[lane];
            ld gravity = (ld)(lane == 1 ? a.m_gravity : 0.0f) * dt;
            next = next + gravity;
            ld step = (ld)v[lane] + next;
            step = step * .5L; step = step * (ld)dt; step = step + *output[lane];
            *output[lane] = (float)step; *nextVelocity[lane] = (float)next;
        }
        ld remaining = (ld)time - dt;
        time = (float)remaining;
    }
    return result;
}
struct Result { bool ok; Vec3 direction, target; float angle, step; double vertical, impact; };
bool same(const Result& a, const Result& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

Result model(Aimer a, double time, float accuracy, bool highArc, Vec3 direction, Vec3 target)
{
    double impact = -1;
    auto finish = [&](bool ok) {
        Result r; std::memset(&r, 0, sizeof r);
        r.ok = ok; r.direction = direction; r.target = target; r.angle = a.m_angle; r.step = a.m_angleStep;
        r.vertical = a.m_verticalExtreme; r.impact = impact; return r;
    };
    const float W = 2.984513f;                                       // .data 0x4B7724
    const bool noSpeed = a.m_speed == 0.0f;                          // 1C7C92
    float relY = a.m_relativePos.y;
    if (noSpeed) relY = (float)((ld)relY + 20.0L);                   // 1C7CCD
    ld s = (ld)a.m_relativePos.x * a.m_relativePos.x;     // 1C7CD9..1C7CEB
    ld y2 = (ld)relY * relY; s = s + y2;
    ld z2 = (ld)a.m_relativePos.z * a.m_relativePos.z; s = s + z2;
    const ld distance = root(s);
    ld p = (ld)a.m_targetVelocity.x * a.m_relativeDir.x;  // 1C7D01..1C7D5B
    ld q = (ld)a.m_targetVelocity.y * a.m_relativeDir.y; p = p + q;
    ld r = (ld)a.m_targetVelocity.z * a.m_relativeDir.z; p = p + r;
    ld c = (ld)a.m_relativeDir.y * a.m_shooterVelocity.y;
    ld e = (ld)a.m_relativeDir.x * a.m_shooterVelocity.x; c = c + e;
    ld f = (ld)a.m_relativeDir.z * a.m_shooterVelocity.z; c = c + f;
    ld d = (ld)a.m_speed - p;
    ld closing = c + d;
    if (above(1.0L, closing)) return finish(false);                 // 1C7D5D
    ld estimate = distance / closing;                       // 1C7D6D
    if (above(0.0L, estimate)) return finish(false);                // 1C7D6F
    const double first = (double)estimate;                           // 1C7D80
    ld at = (ld)time + first;
    double impactAt = (double)at;
    a.getPredictedTargetPosition(impactAt, target);
    auto horizontalRoot = [&]() {
        ld x2 = (ld)target.x * target.x; ld z = (ld)target.z * target.z; x2 = x2 + z; return root(x2);
    };
    ld wideHorizontal = horizontalRoot();
    float horizontal = (float)wideHorizontal;
    if (wideHorizontal == 0.0L) return finish(false);                // 1C7DDB
    float height = target.y;
    if (noSpeed) height = (float)((ld)height + 20.0L);
    float angle;
    if (highArc && above(0.7853982f, a.m_angle)) angle = 1.1780972f; // 1C7E14..1C7E31
    else if (!noSpeed && !(a.m_angle == 666.0f)) angle = a.m_angle; // 1C86E5..1C8721
    else angle = bf2x87::libAtan2fStored(height, horizontal);        // 1C870D
    {
        const float step = a.m_angleStep;                            // 1C7E37..1C7E6A
        float sign = 1.0f;
        if (!above(step, 0.0L)) sign = (step == 0.0f || step != step) ? 0.0f : -1.0f;
        float magnitude = std::fabs(step);
        if (above(0.0001f, magnitude)) magnitude = 0.0001f;
        a.m_angleStep = (float)((ld)magnitude * sign);
    }
    if (highArc && !noSpeed) {
        ld x = (ld)angle + 1.5079645f; x = x * 0.5L; angle = (float)x;   // 1C7E87..1C7E99
        if (above(a.m_angleStep, 0.0L)) a.m_angleStep = -a.m_angleStep;
    }
    bool converged = false;
    int first0 = 0;
    ld count = (ld)accuracy * 8.0L; count = count + 2.0L;     // 1C7EC3..1C7F07
    const ld truncated = std::trunc(count);
    const unsigned iterations = (truncated >= -9223372036854775808.0L && truncated < 9223372036854775808.0L)
        ? (unsigned)(std::uint64_t)(std::int64_t)truncated : 0u;
    unsigned iteration = 0, convergedCount = 0;
    while (convergedCount < iterations) {
        float hx = target.x, hy = 0.0f, hz = target.z;                 // 1C7F50..1C7FE0
        ld xx = (ld)hx * hx; ld yy = (ld)hy * hy; ld zz = (ld)hz * hz;
        ld sq = yy + xx; sq = zz + sq;
        const ld eps = 1.1920929e-07f;
        ld off = sq - 1.0L;
        if (!above(eps, std::fabs((ld)off))) {
            if (above(eps, std::fabs((float)sq))) { hx = 0; hz = 0; }
            else {
                ld inverse = 1.0L / root(sq);                  // 1C8665..1C8696
                hx = (float)(hx * inverse); hy = (float)(hy * inverse); hz = (float)(inverse * hz);
            }
        }
        float projection = (float)(cosine(angle) * a.m_speed);         // 1C7FF9..1C8007
        auto speeds = [&](float& hs, float& vs) {
            ld dot = (ld)a.m_shooterVelocity.y * hy; ld t1 = (ld)a.m_shooterVelocity.x * hx;
            dot = dot + t1; ld t2 = (ld)a.m_shooterVelocity.z * hz; dot = dot + t2;
            dot = dot + projection; hs = (float)dot;
            ld v = sine(angle) * a.m_speed; v = v + a.m_shooterVelocity.y; vs = (float)v;
        };
        float hs, vs;
        speeds(hs, vs);
        if (hs == hs && 0.1f >= hs) return finish(false);             // 1C8061..1C8072
        const bool drag = !(a.m_drag == 0.0f);                          // 1C7ED4..1C7EE0
        ld t = drag ? impactTime(a, horizontal, hs) : (ld)horizontal / hs;  // 1C8640 / 1C8085
        if (above(t, 60.0L)) {                                         // 1C8520..1C8609
            angle = bf2x87::libAtan2fStored(height, horizontal);
            a.m_angle = angle;
            projection = (float)(cosine(angle) * a.m_speed);
            speeds(hs, vs);
            ld again = (ld)time + first;
            a.getPredictedTargetPosition((double)again, target);
            wideHorizontal = horizontalRoot();
            horizontal = (float)wideHorizontal;
            t = drag ? impactTime(a, horizontal, hs) : wideHorizontal / hs;
        }
        if (above(t, 100.0L)) return finish(false);                    // 1C80B5
        Vec3 velocity; velocity.x = hs; velocity.y = vs; velocity.z = 0;
        Vec3 hit; hit.x = 0; hit.y = 0; hit.z = 0;
        const float stored = (float)t;
        a.getPredictedImpactPosition(velocity, stored, hit);
        const float hitHeight = hit.y;
        a.m_verticalExtreme = (double)((ld)stored * 0.5L);
        ld next = (ld)time + stored; impactAt = (double)next;
        a.getPredictedTargetPosition(impactAt, target);
        wideHorizontal = horizontalRoot();
        horizontal = (float)wideHorizontal;
        height = target.y;
        if (noSpeed) height = (float)((ld)height + 20.0L);
        if (a.m_grenade && !a.m_flag69) height = (float)((ld)height - 1.3f);
        if (!std::isfinite((double)wideHorizontal) || !std::isfinite((double)height)) return finish(false);
        if (noSpeed) { converged = true; break; }
        if (iteration == iterations - 1) break;
        if (!(height > hitHeight)) {                                   // 1C8206 UCOMISS, JBE
            if (angle == angle && (ld)-W >= angle) return finish(false);
            if (first0 == 0) first0 = -1; else if (first0 > 0) converged = true;
            if (converged) a.m_angleStep = (float)(0.5L * a.m_angleStep);
            ld n = (ld)angle - a.m_angleStep;
            angle = above(-W, n) ? -W : (float)n;
        } else {
            if (angle == angle && angle >= W) return finish(false);
            if (first0 == 0) first0 = 1; else if (first0 < 0) converged = true;
            if (converged) a.m_angleStep = (float)(0.5L * a.m_angleStep);
            ld n = (ld)angle + a.m_angleStep;
            angle = above(n, W) ? W : (float)n;
        }
        ++iteration;
        if (iteration > 0x400) break;
        if (converged) ++convergedCount;
    }
    a.m_angle = angle;
    if (!converged) {                                                  // 1C8300..1C8346, 1C8434
        const float step = a.m_angleStep;
        ld doubled = (ld)step + step;
        a.m_angleStep = above(doubled, 0.017f) ? 0.017f : (float)doubled;
        if (!above(0.017f, std::fabs(step))) return finish(false);
    }
    ld quotient = cosine(angle) / horizontal;                 // 1C8352..1C8378
    const float storedQuotient = (float)quotient;
    const float x = (float)((ld)target.x * quotient);
    const ld sn = sine(angle);
    ld zq = (ld)storedQuotient * target.z;
    direction.x = x; direction.y = (float)sn; direction.z = (float)zq;
    ld length = zq * zq; ld ss = sn * sn; ld xs = (ld)x * x;   // 1C83B4..1C83C8
    ss = ss + xs; length = length + ss;
    const ld root2 = root(length);
    if (above(0.95f, root2)) return finish(false);                     // 1C83DE
    ld inverse = 1.0L / root2;                                // 1C83F2..1C8409
    direction.x = (float)(direction.x * inverse);
    direction.y = (float)(direction.y * inverse);
    direction.z = (float)(inverse * direction.z);
    impact = impactAt;
    return finish(true);
}
}

int main()
{
    Timer timer;
    CommonSingletonServer::m_iBFTimer = static_cast<IBFTimer*>(&timer);
    unsigned cases = 0, accepted = 0, failures = 0;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    unsigned predictionCases = 0, defaultFailures = 0;
    unsigned impactCases = 0, velocityStoresDiffer = 0;
    for (int mode : {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
        std::fesetround(mode);
        const unsigned beforeFailures = failures;
        // ELF 001C8890..001C88DA: one float store after each multiply/add.
        for (float speed : {35.12345f,199.99998f,800.1234f})
        for (float drag : {0.0f,.002f})
        for (float time : {-.25f,.025f,.075f,101.0f,nan}) {
            Aimer a; a.m_speed=speed; a.m_drag=drag; a.m_gravity=-9.81f;
            a.m_shooterVelocity={-.00234567f,1.234567f,-.9987654f};
            const Vec3 direction={.21234567f,-.7123456f,.61234567f};
            Vec3 velocity;
            const float d[3]={direction.x,direction.y,direction.z};
            const float s[3]={a.m_shooterVelocity.x,a.m_shooterVelocity.y,a.m_shooterVelocity.z};
            float lanes[3];
            for (unsigned lane=0;lane<3;++lane) {
                __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
                    : "=m"(lanes[lane]) : "m"(d[lane]),"m"(speed),"m"(s[lane]) : "st");
                volatile float product=d[lane]*speed;
                volatile float old=product+s[lane];
                velocityStoresDiffer+=mode==FE_TONEAREST && old!=lanes[lane];
            }
            velocity={lanes[0],lanes[1],lanes[2]};
            Vec3 actual={7,8,9};
            const bool accepted=a.getImpactPosition(actual,direction,time);
            const bool expectedAccepted=!(time>100.0f);
            const Vec3 expected=expectedAccepted ? predictedImpact(a,velocity,time) : Vec3{7,8,9};
            auto sameLane=[](float a,float b) {
                return (std::isnan(a)&&std::isnan(b)) || std::memcmp(&a,&b,sizeof a)==0;
            };
            ++impactCases;
            if (accepted!=expectedAccepted || !sameLane(actual.x,expected.x)
                || !sameLane(actual.y,expected.y) || !sameLane(actual.z,expected.z)) {
                ++failures;
                if (mode==FE_TONEAREST)
                    std::fprintf(stderr,"FAIL 001C8850 impact %u mode %d time %a\n",impactCases,mode,time);
            }
        }
        for (float x : {0.0f, 35.0f, 199.99998f, 200.0f, 800.0f, nan})
        for (float drag : {0.0f, .002f, -.01f, nan})
        for (float z : {0.0f, -1.000000119f})
        for (float time : {0.0f, -.25f, .025f, .075f, .9f, nan}) {
            Aimer a; a.m_drag = drag; a.m_gravity = -9.81f;
            const Vec3 v = {x, .0012345f, z}; // x=200, z=0 distinguishes the live root from float 200.
            const Vec3 expected = predictedImpact(a, v, time);
            Vec3 actual; a.getPredictedImpactPosition(v, time, actual);
            auto sameLane = [](float a, float b) {
                return (std::isnan(a) && std::isnan(b)) || std::memcmp(&a, &b, sizeof a) == 0;
            };
            ++predictionCases;
            if (!sameLane(actual.x, expected.x) || !sameLane(actual.y, expected.y) || !sameLane(actual.z, expected.z)) {
                if (++failures <= 5 && mode==FE_TONEAREST) std::fprintf(stderr,
                    "FAIL 001C75D0 prediction %u mode %d x %a drag %a time %a: actual %a %a %a expected %a %a %a\n",
                    predictionCases, mode, x, drag, time, actual.x, actual.y, actual.z,
                    expected.x, expected.y, expected.z);
            }
        }
        std::printf("aimer impact mode %d%s: %u failures\n",mode,
            mode==FE_TONEAREST ? " (gate)" : " (diagnostic)",failures-beforeFailures);
        if (mode==FE_TONEAREST) defaultFailures=failures-beforeFailures;
    }
    std::fesetround(FE_TONEAREST);
    failures=defaultFailures;
    if (!velocityStoresDiffer) {
        ++failures;
        std::fputs("FAIL 001C88DA corpus must distinguish an early product store\n",stderr);
    }
    std::printf("aimer impact position: %u cases, %u early-store differences, %u failures\n",
        impactCases,velocityStoresDiffer,failures);
    {
        Aimer a; Vec3 out = {7, 8, 9};
        const unsigned before = timer.increases;
        a.getPredictedImpactPosition({0, 0, 0}, 1, out);
        ++predictionCases;
        if (out.x != 0 || out.y != 0 || out.z != 0 || std::signbit(out.x)
            || std::signbit(out.y) || std::signbit(out.z) || timer.increases != before) {
            ++failures;
            std::fputs("FAIL 001C7634 zero velocity must return before querying the timer\n", stderr);
        }
    }
    std::fesetround(FE_TONEAREST);
    std::printf("aimer predicted impact: %u cases, %u failures\n", predictionCases, failures);
    std::uint32_t state = 0x2545F491u;
    auto random = [&](float low, float high) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return low + (high - low) * (float)(state & 0xFFFFFF) / 16777216.0f;
    };
    for (int round = 0; round < 600; ++round)
        for (float speed : {0.0f, 35.0f, 160.0f, 800.0f}) {
            Aimer a;
            const float drags[] = {0.0f, 0.0f, 0.002f, 0.0125f};
            a.m_drag = drags[round % 4];
            a.m_gravity = -9.81f;
            a.m_speed = speed;
            a.m_time = 10.0;
            Vec3 rel; rel.x = random(-400, 400); rel.y = random(-60, 80); rel.z = random(-400, 400);
            Vec3 tv; tv.x = random(-15, 15); tv.y = random(-2, 2); tv.z = random(-15, 15);
            Vec3 sv; sv.x = random(-10, 10); sv.y = random(-1, 1); sv.z = random(-10, 10);
            a.setTargetData(rel, tv, sv, nullptr, 10.0);
            const float angles[] = {666.0f, 0.2f, 0.9f, -0.4f, nan};
            const float steps[] = {0.017453292f, -0.01f, 0.0f, 0.00002f, nan};
            a.m_angle = angles[round % 5];
            a.m_angleStep = steps[(round / 5) % 5];
            a.m_grenade = (round % 7) == 0;
            a.m_flag69 = (round % 14) == 0;
            const bool highArc = (round % 3) == 0;
            const float accuracy = (round % 4) * 0.375f;
            const double time = 10.0 + (round % 9) * 0.25;
            Vec3 direction; direction.x = direction.y = direction.z = 7.0f;
            Vec3 target; target.x = target.y = target.z = 0.0f;
            const Result expected = model(a, time, accuracy, highArc, direction, target);
            Aimer b = a;
            Vec3 d = direction, t = target;
            double impact = -1;
            Result actual; std::memset(&actual, 0, sizeof actual);
            actual.ok = b.getFiringDirection(time, accuracy, highArc, d, t, &impact);
            actual.direction = d; actual.target = t; actual.angle = b.m_angle; actual.step = b.m_angleStep;
            actual.vertical = b.m_verticalExtreme; actual.impact = impact;
            ++cases;
            accepted += expected.ok;
            if (!same(expected, actual)) {
                if (++failures <= 5)
                    std::fprintf(stderr, "FAIL 001C7C40 case %u: ok %d/%d dir %.9g %.9g %.9g / %.9g %.9g %.9g angle %.9g/%.9g step %.9g/%.9g\n",
                                 cases, expected.ok, actual.ok, expected.direction.x, expected.direction.y,
                                 expected.direction.z, actual.direction.x, actual.direction.y, actual.direction.z,
                                 expected.angle, actual.angle, expected.step, actual.step);
            }
        }
    std::printf("aimer firing direction: %u cases (%u aimed), %u failures\n", cases, accepted, failures);
    return failures ? 1 : 0;
}
#else
int main() { return 77; }
#endif
