// [TEMP] [CHOSEN, not recovered] Synthetic states and instruction transcriptions for
// the original Linux ia-32 server and BF2.exe client. Production bodies are linked unchanged.
// Objects without an initialized world remain alive until process exit; no lifecycle is tested.
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <type_traits>
#include <xmmintrin.h>
#include <csignal>
#include <execinfo.h>
#include "../../BF2/Core/ClassManager.h"
#include "../../BF2/Core/EventManager.h"
#include "../../BF2/Core/Ids.h"
#include "../../BF2/Core/System.h"
#include "../../BF2/Game/Objects/Object.h"
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "../../BF2/Game/Objects/DefaultAmmoCompTemplate.h"
#include "../../BF2/Game/Objects/GrapplingHookRopeTemplate.h"
#include "../../BF2/Game/Objects/Game/AreaObject.h"
#include "../../BF2/Game/Objects/Game/GrapplingHookRope.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLComp.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "../../BF2/Game/Objects/Networkables/Networkables.h"
#include "../../BF2/Game/Objects/Weapons/AmmoComponents/AmmoComp.h"
#include "../../BF2/Game/Objects/Weapons/AmmoComponents/DefaultAmmoComp.h"
#include "../../BF2/IO/BitStream.h"
#include "../../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
#include "../../BF2/Scene/Object/BinTreeCuller.h"
#include "../../BF2/Scene/Object/QuadTreeCuller.h"

namespace dice { namespace hfe { extern ClassManager* classManager; } }

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks = 0, failures = 0;
const char* rounding;
bool gating = true;
void check(bool ok, const char* label)
{
    ++checks;
    if (!ok) { ++failures; if (gating) std::printf("FAIL [%s] %s\n", rounding, label); }
}
std::uint32_t bits(float f) { std::uint32_t u; std::memcpy(&u, &f, 4); return u; }
float value(std::uint32_t u) { float f; std::memcpy(&f, &u, 4); return f; }
void same(float got, float expected, const char* label)
{
    if (gating && bits(got) != bits(expected))
        std::printf("  got=%08x expected=%08x\n", bits(got), bits(expected));
    check(bits(got) == bits(expected), label);
}
void fault(int signal)
{
    void* frames[30];
    backtrace_symbols_fd(frames, backtrace(frames, 30), 2);
    std::_Exit(128 + signal);
}
class Classes : public ClassManager {
public:
    IBase* createInstance(unsigned cid, unsigned iid, IBase* outer) override {
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        std::abort();
    }
};

// ELF 0x082325BA..CB: ceil -> FSTPS -> CVTTSS2SI -> integer record store.
// BF2.exe 0x0063497D..A5: ceil -> truncating FISTP -> integer store; identical for float inputs.
int baselineOracle(float hp)
{
    const double ceiled = std::ceil(static_cast<double>(hp));
    float narrowed; int result;
    __asm__ volatile("fldl %2; fstps %1; cvttss2si %1, %0"
        : "=r"(result), "=m"(narrowed) : "m"(ceiled) : "st");
    return result;
}
// ELF 0x0816B0EF..0F9: FSUBR positive zero. BF2.exe 0x005FFE1C..34: FLDS/FCHS.
float pointOracle(float component)
{
    const float zero = 0.0f; float result;
#if DEDICATED
    __asm__ volatile("flds %1; fsubrs %2; fstps %0"
        : "=m"(result) : "m"(component), "m"(zero) : "st");
#else
    __asm__ volatile("flds %1; fchs; fstps %0"
        : "=m"(result) : "m"(component) : "st");
#endif
    return result;
}
// BF2.exe 0x005FFE98..AA: arrow Y is loaded and stored without arithmetic.
float loadOracle(float component)
{
    float result;
    __asm__ volatile("flds %1; fstps %0" : "=m"(result) : "m"(component) : "st");
    return result;
}
// ELF 0x0816B198..1B2 / 0x081786D6..DF and BF2.exe 0x005FFE8D..AE /
// 0x005D5656..5F: FLDS, FADDS, FSTPS.
float addOracle(float a, float b)
{
    float result;
    __asm__ volatile("flds %1; fadds %2; fstps %0"
        : "=m"(result) : "m"(a), "m"(b) : "st");
    return result;
}
// ELF 0x0821BC21..64: keep the remainder live across every subtraction, then FCMOVBE.
float ringOracle(const float* values, int head, int tail)
{
    long double remainder;
    __asm__ volatile("fld1; fstpt %0" : "=m"(remainder) : : "st");
    for (int i = head; i != tail; i = (i + 1) & 15)
        __asm__ volatile("fldt %1; fsubs %2; fstpt %0"
            : "=m"(remainder) : "m"(remainder), "m"(values[i]) : "st");
    float result;
#if DEDICATED
    __asm__ volatile("fldt %1; fldz; fucomi %%st(1), %%st; "
                     "fcmovbe %%st(1), %%st; fstp %%st(1); fstps %0"
        : "=m"(result) : "m"(remainder) : "st", "st(1)", "cc");
#else
    // BF2.exe 0x006859A0..C6: live FSUBS, signaling FCOM, parity retains zero/NaN.
    const float zero = 0.0f;
    __asm__ volatile("fldt %1; fcoms %2; fnstsw %%ax; testb $5, %%ah; jp 1f; "
                     "fstp %%st(0); fldz; 1: fstps %0"
        : "=m"(result) : "m"(remainder), "m"(zero) : "ax", "st", "cc");
#endif
    return result;
}
// ELF 0x08257C9D..CC: modulo-32 numerator, zero-extended integer loads, an
// intermediate FSTPS, then two independent FILDLLs, FADDP, FDIVRS and FSTPS.
float reloadOracle(std::uint32_t end, std::uint32_t tick,
                   std::uint32_t reload, std::uint32_t minimum)
{
#if DEDICATED
    const std::int64_t left = static_cast<std::uint32_t>(end - tick);
    const std::int64_t a = reload, b = minimum;
    float result;
    __asm__ volatile("fildll %1; fstps %0; fildll %2; fildll %3; "
                     "faddp; fdivrs %0; fstps %0"
        : "=m"(result) : "m"(left), "m"(a), "m"(b) : "st", "st(1)");
#else
    // BF2.exe 0x0062221B..53: signed FILD + unsigned bias, numerator kept live,
    // minimum then reload, each converted independently; FADDP, FDIVRP, FSTPS.
    const std::uint32_t left = end - tick;
    const float bias = 4294967296.0f;
    float result;
    __asm__ volatile("fildl %[left]; testl $0x80000000, %[left]; jz 1f; fadds %[bias]; 1: "
                     "fildl %[minimum]; testl $0x80000000, %[minimum]; jz 2f; fadds %[bias]; 2: "
                     "fildl %[reload]; testl $0x80000000, %[reload]; jz 3f; fadds %[bias]; 3: "
                     "faddp; fdivrp; fstps %[result]"
        : [result] "=m"(result)
        : [left] "m"(left), [minimum] "m"(minimum), [reload] "m"(reload), [bias] "m"(bias)
        : "st", "st(1)", "st(2)", "cc");
#endif
    return result;
}

class Armor : public ArmorGLComp {
public:
    explicit Armor(ArmorGLCompTemplate* t) : ArmorGLComp(t) {}
    void setHitPoints(float hp) override { m_hitPoints = hp; }
};
void baselineCases()
{
    static_assert(std::is_same<decltype(DestroyableObjectNetworkable::BaseLine::hitPoints), int>::value,
                  "ELF +0x08 is an integer");
    static_assert(sizeof(DestroyableObjectNetworkable::BaseLine) == 24, "six dwords per baseline");
    auto* t = new ArmorGLCompTemplate;
    auto* armor = new Armor(t);
    auto* object = new Object(nullptr);
    object->m_armorComponent = armor;
    const float inputs[] = {100.0f, 100.1f, -100.1f, 0.1f, -0.1f, 0.0f, -0.0f,
        16777218.0f, 2147483520.0f, 2147483648.0f, -2147483648.0f,
        value(0x7fc12345), value(0x7f800000), value(0xff800000)};
    for (float hp : inputs) {
        armor->m_hitPoints = hp;
        const int expected = baselineOracle(hp);
        DestroyableObjectNetworkable n;
        check(n.init(object), "baseline 0x08232540 initialization");
        int stored;
        std::memcpy(&stored, &n.m_baselines[0].hitPoints, 4);
        if (gating && stored != expected)
            std::printf("  stored=%08x expected=%08x\n", static_cast<unsigned>(stored),
                        static_cast<unsigned>(expected));
        check(stored == expected, "baseline 0x082325CB integer store");
        check(n.m_next == 0 && n.m_head == 0 && n.m_prev == 0, "baseline initial cursors");
        for (int i = 0; i < 4; ++i) {
            same(n.m_baselines[i].time, 0.0f, "baseline initialized time");
            check(!n.m_baselines[i].byte04, "baseline initialized byte");
            same(n.m_baselines[i].lastHitDirection.x, 0.0f, "baseline initialized direction x");
            same(n.m_baselines[i].lastHitDirection.y, 0.0f, "baseline initialized direction y");
            same(n.m_baselines[i].lastHitDirection.z, 0.0f, "baseline initialized direction z");
        }
        // Slots 1..3 are unwritten by init in retail. Rotation writes each before comparison.
        armor->m_hitPoints = 100.9f;
        unsigned mask = 0;
        for (int i = 1; i <= 5; ++i) {
            const int previous = n.m_head;
            n.updateStateMask(&mask);
            check(n.m_prev == previous && n.m_head == (i & 3) && n.m_next == n.m_head,
                  "baseline 0x082325EC..FE rotation");
            check(n.m_baselines[n.m_next].hitPoints == 100, "baseline 0x0823262A truncation");
        }
        mask = 0;
        armor->m_hitPoints = 100.1f;
        n.updateStateMask(&mask);
        check(mask == 0, "baseline integer comparison ignores same truncated fraction");
    }
    armor->m_hitPoints = 100.9f;
    t->m_maxHitPoints = 1000.0f; t->m_maxWreckHitPoints = 10.9f;
    DestroyableObjectNetworkable n;
    n.init(object);
    unsigned mask = 0; n.updateStateMask(&mask);
    unsigned char buffer[32] = {};
    io::BitStream output(buffer, sizeof(buffer));
    check(n.getNetUpdate(output, nullptr, 1, 0), "baseline writer accepts integer snapshot");
    io::BitStream input(buffer, sizeof(buffer));
    input.setBitSize(12);
    unsigned wireMask = 0, wireHP = 0;
    input.readBits(&wireMask, 2); input.readBits(&wireHP, 10);
    check(wireMask == 1 && wireHP == 110, "baseline 0x08232905..13 integer wreck addition");
    unsigned char received[32] = {};
    io::BitStream packet(received, sizeof(received));
    const unsigned one = 1, raw = 111;
    packet.writeBits(&one, 2); packet.writeBits(&raw, 10);
    io::BitStream incoming(received, sizeof(received));
    incoming.setBitSize(12);
    n.setNetUpdate(incoming, 0.25f, true, nullptr, 0);
    check(n.m_baselines[n.m_next].hitPoints == 101, "baseline 0x082330A1 decoded integer store");
    same(armor->m_hitPoints, 101.0f, "baseline 0x08232DD9 integer converted to armor float");
    unsigned char unchanged[32] = {};
    io::BitStream carry(unchanged, sizeof(unchanged));
    carry.setBitSize(2);
    const int old = n.m_next;
    n.setNetUpdate(carry, 0.5f, false, nullptr, 0);
    check(n.m_next == ((old + 1) & 3) && n.m_baselines[n.m_next].hitPoints == 101,
          "baseline 0x08232CBA..BE copied integer on rotation");
}

class Arrow : public Object {
public:
    Arrow() : Object(nullptr) {}
    Vec3 position = {}; int initialized = 0, placed = 0;
    void init() override { ++initialized; }
    void setAbsolutePosition(const Vec3& p) override { position = p; ++placed; }
};
class ArrowTemplate : public SimpleObjectTemplate {
public:
    Arrow* arrow = new Arrow;
    IObject* createObject() const override { return arrow; }
};
class Templates : public ObjectTemplateManager {
public:
    ArrowTemplate* arrow = new ArrowTemplate;
    bool present = false;
    IObjectTemplate* getTemplate(const std::string& name) const override {
        check(name == "DirectionArrow", "area arrow template lookup");
        return present ? arrow : nullptr;
    }
};
class Area : public AreaObject {
public:
    explicit Area(AreaObjectTemplate* t) : AreaObject(t) {}
    Vec3 first = {}, second = {}; mutable int reads = 0;
    const Vec3& getAbsolutePosition() const override { return ++reads == 1 ? first : second; }
};
void areaCases()
{
    auto* templates = new Templates;
    objectTemplateManager = templates;
    auto* t = new AreaObjectTemplate;
    t->m_triggerRadius = 0;
    auto* area = new Area(t);
    const float inputs[] = {0.0f, -0.0f, 0.1f, -0.1f, 12345.678f,
        value(0x7fc12345), value(0x7f812345), value(0x7f800000), value(0xff800000)};
    for (bool present : {false, true}) for (unsigned i = 0; i < 9; ++i) {
        const float component = inputs[i], z = inputs[(i + 3) % 9], secondY = inputs[(i + 5) % 9];
        templates->present = present;
        area->reads = 0;
        area->first = {component, component, z};
        area->second = {0.1f, secondY, -0.1f};
        std::feclearexcept(FE_ALL_EXCEPT);
        const float expectedX = pointOracle(component), expectedZ = pointOracle(z);
#if DEDICATED
        (void)pointOracle(component); // ELF also evaluates the unused Y term.
        const float arrowY = present ? addOracle(0.0f, secondY) : 0.0f;
#else
        const float arrowY = present ? loadOracle(secondY) : 0.0f;
#endif
        const float arrowX = present ? addOracle(expectedX, 0.1f) : 0.0f;
        const float arrowZ = present ? addOracle(expectedZ, -0.1f) : 0.0f;
        const int expectedInvalid = std::fetestexcept(FE_INVALID);
        std::feclearexcept(FE_ALL_EXCEPT);
        const int old = static_cast<int>(t->m_linePoints.size());
        const int initialized = templates->arrow->arrow->initialized;
        const int placed = templates->arrow->arrow->placed;
        area->addAbsolutePoint();
        // addLinePoint's bounds comparisons can additionally signal for quiet NaNs.
        check((std::fetestexcept(FE_INVALID) & expectedInvalid) == expectedInvalid,
              "area FLDS raises invalid for signaling inputs");
        check(t->m_linePoints.size() == static_cast<unsigned>(old + 1), "area point appended");
        same(t->m_linePoints.back().x, expectedX, "area point x instruction result");
        same(t->m_linePoints.back().y, expectedZ, "area point z instruction result");
        check(area->reads == (present ? 2 : 1), "area position read again only for arrow");
        check(templates->arrow->arrow->initialized == initialized + present &&
              templates->arrow->arrow->placed == placed + present, "area arrow init and placement count");
        if (present) {
            same(templates->arrow->arrow->position.x, arrowX, "area arrow x");
            same(templates->arrow->arrow->position.y, arrowY, "area arrow y");
            same(templates->arrow->arrow->position.z, arrowZ, "area arrow z");
        }
    }
    // A signaling Y alone is evaluated only by the ELF when there is no arrow.
    templates->present = false; area->reads = 0;
    area->first = {2.0f, value(0x7f812345), -3.0f};
    std::feclearexcept(FE_ALL_EXCEPT);
    area->addAbsolutePoint();
    check(bool(std::fetestexcept(FE_INVALID)) == bool(DEDICATED), "area unused Y evaluation");
}

void ringCases()
{
    auto* t = new ArmorGLCompTemplate;
    Armor armor(t);
    Object* sentinels[16];
    for (int i = 0; i < 16; ++i) sentinels[i] = new Object(nullptr);
    auto insert = [&](int head, int tail, const float* initial) {
        armor.m_colHead = head; armor.m_colTail = tail;
        for (int i = 0; i < 16; ++i) {
            armor.m_colValues[i] = initial[i]; armor.m_colObjects[i] = sentinels[i];
        }
        std::feclearexcept(FE_ALL_EXCEPT);
        const float expected = ringOracle(initial, head, tail);
        const int expectedInvalid = std::fetestexcept(FE_INVALID);
        std::feclearexcept(FE_ALL_EXCEPT);
        armor.addColObject(nullptr);
        check(std::fetestexcept(FE_INVALID) == expectedInvalid, "ring FUCOMI invalid flag");
        for (int i = 0; i < 16; ++i) {
            same(armor.m_colValues[i], i == tail ? expected : initial[i], "ring exact value fields");
            check(armor.m_colObjects[i] == (i == tail ? nullptr : sentinels[i]), "ring exact object fields");
        }
        const int next = (tail + 1) & 15;
        check(armor.m_colTail == next, "ring 0x0821BC6D tail wraps");
        check(armor.m_colHead == (next == head ? (next + 1) & 15 : head),
              "ring 0x0821BC78 head advances on overlap");
    };
    float initial[16];
    const float inputs[] = {0.0f, -0.0f, 0.1f, 0.33333334f, -0.1f, 1.0f, 2.0f,
        value(0x7fc12345), value(0x7f812345), value(0x7f800000), value(0xff800000)};
    for (float v : inputs) {
        for (float& f : initial) f = v;
        insert(0, 0, initial); insert(0, 1, initial); insert(0, 15, initial);
        insert(14, 15, initial); insert(1, 0, initial); insert(15, 14, initial);
    }
    // Cancellation distinguishes repeated live subtraction from one minus a float sum.
    for (float& f : initial) f = 0.0f;
    initial[0] = 16777216.0f; initial[1] = 0.1f; initial[2] = -16777216.0f;
    insert(0, 3, initial);
    // Exact cancellation yields +0 in nearest and -0 in downward rounding.
    initial[0] = 2.0f; initial[1] = -1.0f;
    insert(0, 2, initial);
    armor.clearColObjectList();
    for (int i = 0; i < 16; ++i) { armor.m_colValues[i] = 0; armor.m_colObjects[i] = nullptr; }
    // Sixteen insertions: the sixteenth makes tail zero and head one, retaining fifteen entries.
    for (int i = 0; i < 16; ++i) {
        const float expected = ringOracle(armor.m_colValues, armor.m_colHead, armor.m_colTail);
        armor.addColObject(sentinels[i]);
        check(armor.m_colTail == ((i + 1) & 15), "ring successive insertion tail");
        check(armor.m_colHead == (i == 15 ? 1 : 0), "ring sixteen insertions head");
        same(armor.m_colValues[i], expected, "ring successive remainder");
    }
}

unsigned ticks[2], tickReads;
class Reload : public DefaultAmmoComp {
public:
    explicit Reload(DefaultAmmoCompTemplate* t) : DefaultAmmoComp(t) {}
    mutable unsigned manualCalls = 0, readsAtManual = 0; mutable int flagsAtManual = 0;
    float getReloadTimeLeftInPercent() const override {
        ++manualCalls; readsAtManual = tickReads; flagsAtManual = std::fetestexcept(FE_ALL_EXCEPT);
        return -0.25f;
    }
};
void reloadCases()
{
    auto* t = new DefaultAmmoCompTemplate;
    Reload ammo(t);
    struct Case { unsigned start, reload, minimum, firstTick, secondTick; };
    const Case cases[] = {
        {100, 30, 7, 101, 101}, {100, 30, 7, 130, 130}, {100, 30, 7, 131, 131},
        {100, 30, 7, 129, 131}, {100, 30, 7, 131, 130},
        {0x80000000u, 30, 7, 0x80000001u, 0x80000001u},
        {0x90000000u, 30, 7, 100, 100},
        {0xfffffff0u, 30, 7, 0xffffffffu, 0},
        {0x12345678u, 0xf1234567u, 0x71234567u, 0x01234567u, 0},
        {0, 0xffffffffu, 0xffffffffu, 17, 17}, {0, 16777217, 3, 0, 0},
        {0, 0, 0, 0, 0}, {1, 0, 0, 0, 0}, {0, 0, 0, 1, 1}
    };
    for (const Case& c : cases) for (bool automatic : {false, true}) {
        ammo.m_autoReloadStartTick = c.start;
        std::memcpy(&t->m_reloadTimeTimes30, &c.reload, 4);
        std::memcpy(&t->m_minimumTimeToReloadTimes30, &c.minimum, 4);
        t->m_autoReload = automatic;
        ticks[0] = c.firstTick; ticks[1] = c.secondTick; tickReads = 0;
        ammo.manualCalls = 0;
        std::feclearexcept(FE_ALL_EXCEPT);
        const float ratio = reloadOracle(c.start + c.reload, c.firstTick, c.reload, c.minimum);
        const int expectedFlags = std::fetestexcept(FE_ALL_EXCEPT);
        std::feclearexcept(FE_ALL_EXCEPT);
        const float actual = ammo.getTotalReloadTimeLeftInPercent();
        // ELF 0x08257CF7..FD / BF2.exe 0x00622276..83: unsigned end >= second tick;
        // BF2.exe's expiry load at 0x00622283 reads positive zero from 0x0093C850.
        const float expected = automatic ? (c.start + c.reload >= c.secondTick ? ratio : 0.0f) : -0.25f;
        same(actual, expected, "reload quotient and unsigned selection");
        check(tickReads == (automatic ? 2u : 1u), "reload first tick precedes manual/automatic branch");
        check(ammo.manualCalls == (automatic ? 0u : 1u), "reload manual virtual dispatch count");
        if (!automatic) {
            check(ammo.readsAtManual == 1, "reload tick read before manual virtual dispatch");
            check((ammo.flagsAtManual & (FE_INVALID | FE_DIVBYZERO)) ==
                  (expectedFlags & (FE_INVALID | FE_DIVBYZERO)), "reload arithmetic before manual virtual dispatch");
        }
    }
}

void ropeCases()
{
    auto* t = new GrapplingHookRopeTemplate;
    auto* rope = new GrapplingHookRope(t);
    same(GrapplingHookRope::m_gravity.x, 0.0f, "rope gravity x");
    same(GrapplingHookRope::m_gravity.y, value(0xbcf5c28f), "rope gravity 0x0817F61C y");
    same(GrapplingHookRope::m_gravity.z, 0.0f, "rope gravity z");
    rope->applyForces();
    check(rope->m_particles.empty(), "rope empty range");
    const float inputs[] = {0.0f, -0.0f, 0.1f, -0.1f, 0.03f,
        value(0x7fc12345), value(0x7f812345), value(0x7f800000), value(0xff800000)};
    for (float v : inputs) for (bool pinned : {false, true}) {
        rope->m_particles.clear(); rope->m_particles.resize(3);
        for (RopeParticle& p : rope->m_particles) {
            p.m_force = {v, v, v}; p.m_eventFlag = pinned;
            p.m_position = {1, 2, 3}; p.m_previousPosition = {4, 5, 6};
            p._state24 = 7; p._byte28 = true;
        }
        const float expectedY = pinned ? v : addOracle(value(0xbcf5c28f), v);
        rope->applyForces();
        for (const RopeParticle& p : rope->m_particles) {
            same(p.m_force.x, v, "rope 0x081786D6 leaves force.x bits untouched");
            same(p.m_force.y, expectedY, "rope 0x081786DF force.y store");
            same(p.m_force.z, v, "rope 0x081786D6 leaves force.z bits untouched");
            check(p.m_eventFlag == pinned && p._byte28 && p._state24 == 7 &&
                  p.m_position.x == 1 && p.m_position.y == 2 && p.m_position.z == 3 &&
                  p.m_previousPosition.x == 4 && p.m_previousPosition.y == 5 && p.m_previousPosition.z == 6,
                  "rope remaining particle fields preserved");
        }
    }
}
} // namespace

extern "C" int __wrap__ZN4dice3hfe9WorldPref12getTickCountEv()
{
    check(tickReads < 2, "reload at most two tick reads");
    const unsigned u = ticks[tickReads++ & 1]; int result;
    std::memcpy(&result, &u, 4); return result;
}
#if !DEDICATED
// The unrelated ArmorGLComp effect path must never be exercised by this fixture.
extern "C" bool __wrap__ZN4dice3hfe11isDedicatedEv()
{
    std::fprintf(stderr, "shape numeric: unexpected dice::hfe::isDedicated effect dependency\n");
    std::fflush(stderr);
    std::abort();
}
#endif
extern "C" int __wrap_main(int argc, char** argv)
{
    std::signal(SIGSEGV, fault); std::signal(SIGABRT, fault);
    g_system = new System;
    dice::hfe::eventManager = new EventManager;
    dice::hfe::classManager = new Classes;
    objectManager = new ObjectManager;
    fenv_t saved; std::fegetenv(&saved);
    unsigned short originalCW; __asm__ volatile("fnstcw %0" : "=m"(originalCW));
    const unsigned originalSSE = _mm_getcsr();
    const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    const char* names[] = {"nearest", "down", "up", "zero"};
    int nearestChecks = 0, nearestFailures = 0, environmentFailures = 0;
    for (int mode = 0; mode < 4; ++mode) {
        rounding = names[mode];
        gating = mode == 0;
        std::fesetround(modes[mode]);
        unsigned short cw; __asm__ volatile("fnstcw %0" : "=m"(cw));
#if DEDICATED
        cw = static_cast<unsigned short>((cw & ~0x0300u) | 0x0300u);
#else
        cw = static_cast<unsigned short>(cw & ~0x0300u); // BF2.exe's client precision policy.
#endif
        __asm__ volatile("fldcw %0" : : "m"(cw));
        __asm__ volatile("fnstcw %0" : "=m"(cw));
        const unsigned sse = _mm_getcsr();
        if (((cw >> 10) & 3) != ((sse >> 13) & 3) ||
            (mode == 0 && ((cw & 0x0c00u) || (sse & 0x6000u)))) {
            if (mode == 0) ++environmentFailures;
            std::printf("%s rounding environment: cw=%04x mxcsr=%08x\n", mode == 0 ? "FAIL" : "DIAG", cw, sse);
            continue; // Never execute a mixed x87/SSE mode.
        }
        struct Group { const char* name; void (*run)(); } groups[] = {
            {"baseline", baselineCases}, {"area", areaCases}, {"ring", ringCases},
            {"reload", reloadCases}, {"rope", ropeCases}};
        for (const Group& group : groups) {
            if (argc > 1 && std::strcmp(argv[1], group.name) != 0) continue;
            const int before = failures, count = checks;
            group.run();
            std::printf("%s [%s] %s: %d checks, %d %s\n",
                        gating ? (failures == before ? "PASS" : "FAIL") : "DIAG",
                        rounding, group.name, checks - count, failures - before,
                        gating ? "failures" : "mismatches");
            std::fflush(stdout);
        }
        if (mode == 0) { nearestChecks = checks; nearestFailures = failures; }
    }
    std::fesetenv(&saved);
    __asm__ volatile("fldcw %0" : : "m"(originalCW)); _mm_setcsr(originalSSE);
    std::printf("shape numeric: nearest %d checks, %d failures; diagnostic %d checks, %d mismatches\n",
                nearestChecks, nearestFailures, checks - nearestChecks, failures - nearestFailures);
    return nearestFailures || environmentFailures ? 1 : 0;
}
