// [TEMP] [CHOSEN, not recovered] Match the fixture's supported image and platform.
#if !DEDICATED
// [TEMP] [CHOSEN, not recovered] Content-free checks of cited client value helpers.
// Production source: Scene/Object/Object.cpp
#include "../BF2/Game/Objects/Base/SimpleObjectTemplate.h"
#include "../BF2/Game/Objects/CameraTemplate.h"
#include "../BF2/Game/Objects/TemplateLeaves.h"
#include "../BF2/Game/Objects/RotationalBundleLeaves.h"
#include "../BF2/Game/Objects/Object.h"
#include "../BF2/Math/Mat4.h"
#include <sstream>
#include "../BF2/External/BFMeme/System.h"
#include "../BF2/Menu/Ref2System.h"
#include "../BF2/Menu/LocaleStringData.h"
#include "../BF2/External/BFMeme/Pointer.h"
#include "../BF2/External/BFMeme/NamedObjectRegistry.h"
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace dice { namespace hfe { namespace menu {
// [TEMP] Installs only the already typed locale collaborator for this check.
struct Ref2SystemLocaleFixture {
    static void install(Ref2System& system, ILocaleLookup* lookup) { system.m_field684 = lookup; }
};
} } }
namespace {
unsigned checks, failures;
void check(bool value, const char* evidence)
{
    ++checks;
    if (!value) { ++failures; std::fprintf(stderr, "FAIL %s\n", evidence); }
}
float number(std::uint32_t bits) { float value; std::memcpy(&value, &bits, 4); return value; }
std::uint32_t bits(float value) { std::uint32_t result; std::memcpy(&result, &value, 4); return result; }
struct Simple : SimpleObjectTemplate {
    const Math::Vec2& maximum() const { return m_animatedUVTranslationMax; }
};
struct Transform : Object {
    Transform() : Object(nullptr) {}
    mutable unsigned absoluteReads = 0, relativeReads = 0;
    unsigned absoluteWrites = 0, relativeWrites = 0;
    const Mat4* written = nullptr;
    Mat4 absolute = {}, relative = {};
    void parent(bool value) { m_parent = value ? this : nullptr; }
    const Mat4& getAbsoluteTransformation() const override { ++absoluteReads; return absolute; }
    const Mat4& getRelativeTransformation() const override { ++relativeReads; return relative; }
    void setAbsoluteTransformation(const Mat4& value) override { ++absoluteWrites; written = &value; }
    void setRelativeTransformation(const Mat4& value) override { ++relativeWrites; written = &value; }
};
// [TEMP] Only the parent's inverse is supplied; position writes use the real Object body.
struct PositionObject : Object {
    PositionObject() : Object(nullptr) {}
    Mat4 inverse = {}, relative = {};
    mutable unsigned inverseReads = 0;
    void attach(PositionObject* parent) { m_parent = parent; m_relativeTransformation = &relative; }
    const Mat4& getInvAbsoluteTransformation() const override { ++inverseReads; return inverse; }
};
struct MenuSystem : dice::meme::System {
    MenuSystem() : System(0, 0) {}
    void registry(dice::meme::NameTreeNode* value) { m_registry = value; }
};
struct MenuPointer : dice::meme::Pointer {
    dice::meme::System* seen = nullptr;
    int first = 0, index = 0, second = 0;
    unsigned calls = 0;
    bool event1(dice::meme::System* s, int a, int i, int b) override
    { seen = s; first = a; index = i; second = b; ++calls; return false; }
    bool event2(dice::meme::System* s, int a, int i) override
    { seen = s; first = a; index = i; ++calls; return false; }
};
struct MenuRegistry : dice::meme::NameTreeNode {
    dice::meme::System* seen = nullptr;
    dice::meme::Object* object = nullptr;
    bool result = false;
    unsigned calls = 0;
    bool eraseObject(dice::meme::System* s, dice::meme::Object* o) override
    { seen = s; object = o; ++calls; return result; }
};

#if defined(__x86_64__) || defined(__i386__)
// BF2.exe 0x00647CCB..0x00647D09, including the prefill before reading b.
void sumOracle(Math::Vec3& result, const Math::Vec3& a, const Math::Vec3& b, float scale)
{
    float products[2];
    __asm__ volatile(
        "flds 8(%[a])\n\tflds 4(%[a])\n\tmovl 0(%[a]), %%eax\n\t"
        "fsts 4(%[out])\n\tmovl %%eax, 0(%[out])\n\t"
        "fld %%st(1)\n\tfstps 8(%[out])\n\t"
        "flds %[s]\n\tfmuls 0(%[b])\n\t"
        "flds %[s]\n\tfmuls 4(%[b])\n\tfstps 0(%[p])\n\t"
        "flds %[s]\n\tfmuls 8(%[b])\n\tfstps 4(%[p])\n\t"
        "fadds 0(%[out])\n\tfstps 0(%[out])\n\t"
        "fadds 0(%[p])\n\tfstps 4(%[out])\n\t"
        "flds 4(%[p])\n\tfadd %%st(1), %%st\n\tfstps 8(%[out])\n\tfstp %%st(0)"
        : : [a] "r"(&a), [b] "r"(&b), [out] "r"(&result), [p] "r"(products), [s] "m"(scale)
        : "eax", "memory", "st", "st(1)", "st(2)", "st(3)");
}

// BF2.exe 0x008007C3..0x00800808, with only register/argument locations adapted.
Math::Vec4 oracle(const Math::Vec4& a, float t, const Math::Vec4& b)
{
    Math::Vec4 result;
    __asm__ volatile(
        "fld1\n\tfsubs %[t]\n\t"
        "fld %%st(0)\n\tfmuls 0(%[a])\n\tflds %[t]\n\tfmuls 0(%[b])\n\t"
        "faddp %%st, %%st(1)\n\tfstps 0(%[out])\n\t"
        "fld %%st(0)\n\tfmuls 4(%[a])\n\tflds %[t]\n\tfmuls 4(%[b])\n\t"
        "faddp %%st, %%st(1)\n\tfstps 4(%[out])\n\t"
        "fld %%st(0)\n\tfmuls 8(%[a])\n\tflds %[t]\n\tfmuls 8(%[b])\n\t"
        "faddp %%st, %%st(1)\n\tfstps 8(%[out])\n\t"
        "fmuls 12(%[a])\n\tflds %[t]\n\tfmuls 12(%[b])\n\t"
        "faddp %%st, %%st(1)\n\tfstps 12(%[out])"
        : : [a] "r"(&a), [b] "r"(&b), [out] "r"(&result), [t] "m"(t)
        : "memory", "st", "st(1)", "st(2)");
    return result;
}
#endif
}

extern "C" int bf2ClientCheckMain(int, char**)
{
    auto* simple = new Simple;
    Math::Vec2 maximum = {number(0x7f800001), number(0x7f800002)};
    std::feclearexcept(FE_ALL_EXCEPT);
    simple->setAnimatedUVTranslationMax(maximum);
    check(bits(simple->maximum().x) == 0x7f800001 && bits(simple->maximum().y) == 0x7fc00002,
          "5539D5 FLD y; 5539D8 MOV x; 5539DA FSTP y then MOV x");
    check(std::fetestexcept(FE_INVALID) != 0, "5539D5 signaling NaN load");
    simple->setAnimatedUVTranslationMax(simple->maximum());
    check(bits(simple->maximum().x) == 0x7f800001, "5539CB self-reference preserves integer-copied x");

    auto* camera = new CameraTemplate;
    Math::Vec3 color = {number(0x7f800001), number(0x7f800002), number(0x7f800003)};
    std::feclearexcept(FE_ALL_EXCEPT);
    camera->setInsideStaticSunColor(color);
    const Math::Vec3& saved = camera->getInsideStaticSunColor();
    check(bits(saved.x) == 0x7f800001 && bits(saved.y) == 0x7fc00002 && bits(saved.z) == 0x7fc00003,
          "55A3BD/55A3C0 FLD z/y, 55A3C3 MOV x; stores y/x/z");
    check(std::fetestexcept(FE_INVALID) != 0, "55A3BD signaling NaN load");

    auto* wing = new WingTemplate;
    auto* windows = new DestroyableWindowsBundleTemplate;
    std::feclearexcept(FE_ALL_EXCEPT);
    wing->setPositionOffset(color);
    windows->setWindowSizeVector(color);
    check(std::memcmp(&wing->m_positionOffset, &color, sizeof(color)) == 0,
          "57E018/57E01E/57E025 copy three value words");
    check(std::memcmp(&windows->windowSizeVector, &color, sizeof(color)) == 0,
          "523584/523589/52358F copy three value words");
    check(std::fetestexcept(FE_INVALID) == 0, "523578/57E00E have no floating instruction");

    auto* object = new Transform;
    Mat4 value = {};
    auto* localeSystem = new menu::Ref2System(800, 600);
    check(localeSystem->lookupString(123).empty(),
          "7AD790 absent locale collaborator constructs an empty wide string");
    struct LocaleLookup : menu::ILocaleLookup {
        int calls = 0, lastId = 0;
        void addRef() override { std::abort(); }
        int getRef() override { std::abort(); }
        int release() override { std::abort(); }
        void* queryInterface(unsigned int) const override { std::abort(); }
        std::wstring lookup(int id) override { ++calls; lastId = id; return L"A\u00e9"; }
    } lookup;
    menu::Ref2SystemLocaleFixture::install(*localeSystem, &lookup);
    dice::meme::LocaleStringData locale;
    locale.setFloat(localeSystem, 42);
    check(locale.getCharacter(localeSystem, 0) == 'A' && lookup.calls == 1 && lookup.lastId == 42,
          "7D4C50 marks cache valid and forwards id through7AD790 slot10");
    check(locale.getCharacter(localeSystem, 1) == 0xe9 && lookup.calls == 1,
          "7D4C50 cache hit returns unsigned16 character without another lookup");
    locale.invalidate();
    check(locale.getCharacter(localeSystem, 0) == 'A' && lookup.calls == 2,
          "7D4CC0 invalidation makes7D4C50 refill");
    locale.setFloat(localeSystem, 7);
    check(locale.getCharacter(localeSystem, 2) == 0 && lookup.calls == 3 && lookup.lastId == 7,
          "7D4C10 id change invalidates;7D4C50 out-of-range character is zero");
    // BF2.exe 437512 zeroes all row components; 7125FB parses four rows.
    Mat4 parsed;
    std::istringstream matrixText("[1/2/3/4][5/6/7/8][9/10/11/12][13/14/15/16]");
    matrixText >> parsed;
    for (int i = 0; i < 16; ++i)
        check(parsed.m[i] == i + 1, "7125FB four bracketed Vec4 extractions");
    const Mat4 pointMatrix = {{2,3,5,0,7,11,13,0,17,19,23,0,29,31,37,1}};
    Vec3 point = {2,3,5};
    pointMatrix.transformPoint(point);
    check(point.x == 139 && point.y == 165 && point.z == 201,
          "505E3D in-place transform waits for all three results (505DE1)");
    auto* positionParent = new PositionObject;
    auto* positionChild = new PositionObject;
    positionParent->inverse = pointMatrix;
    positionChild->attach(positionParent);
    positionChild->relative.m[12] = 2;
    positionChild->relative.m[13] = 3;
    positionChild->relative.m[14] = 5;
    positionChild->Object::setAbsolutePosition(
        *reinterpret_cast<const Vec3*>(&positionChild->relative.m[12]));
    check(positionChild->relative.m[12] == 139 && positionChild->relative.m[13] == 165 &&
          positionChild->relative.m[14] == 201,
          "71E576 calls505DE1: aliased relative position uses all original input components");
    check(positionParent->inverseReads == 1, "71E560 queries the parent's inverse exactly once");
    Mat4 compound = pointMatrix;
    compound *= Mat4::getIdentity();
    check(std::memcmp(compound.m, pointMatrix.m, sizeof(compound.m)) == 0,
          "5CA3A0 copies left operand before affine mult");
    object->parent(false);
    check(&object->getTransformation() == &object->absolute && object->absoluteReads == 1 &&
          object->relativeReads == 0, "4C4B40 parent absent: virtual +80");
    object->setTransformation(value);
    check(object->written == &value && object->absoluteWrites == 1 && object->relativeWrites == 0,
          "4C4B60 parent absent: virtual +88, same reference");
    object->parent(true);
    check(&object->getTransformation() == &object->relative && object->relativeReads == 1,
          "4C4B40 parent present: virtual +E4");
    object->setTransformation(value);
    check(object->written == &value && object->absoluteWrites == 1 && object->relativeWrites == 1,
          "4C4B60 parent present: virtual +E8, same reference");

    auto* menu = new MenuSystem;
    auto* pointer = new MenuPointer;
    check(menu->pointerEvent1(3, 4, 5) && menu->pointerEvent2(6, 7),
          "82A2D0/82A2E0 -> 828DF0/828E20 null Pointer returns true");
    menu->getPointerObject() = pointer;
    check(menu->pointerEvent1(3, 4, 5) && menu->pointerEvent2(6, 7) && !pointer->calls,
          "828DF0/828E20 disabled Pointer skips virtual event dispatch");
    pointer->setEnabled(true);
    check(!menu->pointerEvent1(3, 4, 5) && pointer->seen == menu && pointer->first == 3 &&
          pointer->index == 4 && pointer->second == 5 && pointer->calls == 1,
          "82A2D0 -> 828DF0: exact receiver/three words/Boolean result");
    check(!menu->pointerEvent2(6, 7) && pointer->seen == menu && pointer->first == 6 &&
          pointer->index == 7 && pointer->calls == 2,
          "82A2E0 -> 828E20: exact receiver/two words/Boolean result");
    auto* registry = new MenuRegistry;
    menu->registry(registry);
    check(!menu->eraseObject(pointer) && registry->seen == menu && registry->object == pointer &&
          registry->calls == 1, "82A320 registry virtual +30 forwards System and Object, false result");
    registry->result = true;
    check(menu->eraseObject(nullptr) && registry->object == nullptr && registry->calls == 2,
          "82A320 registry virtual +30 retains null Object and true result");

#if defined(__x86_64__) || defined(__i386__)
    unsigned short oldControl, control;
    __asm__ volatile("fnstcw %0" : "=m"(oldControl));
    control = static_cast<unsigned short>(oldControl & ~0x300u);
    __asm__ volatile("fldcw %0" : : "m"(control));
    const Math::Vec4 cases[] = {{1, -2, 3, -4}, {0, -0.0f, 0, -0.0f},
        {16777216, 1.00000011920928955078125f, 1e-30f, 1e30f},
        {-16777215, -1, 1e-30f, -1e30f},
        {std::numeric_limits<float>::infinity(), 1, 2, 3},
        {number(0x7f800001), number(0x7f800002), number(0x7f800003), number(0x7f800004)}};
    const float weights[] = {0, 1, -1, 2, 0.5f, 0.1f, number(0x3f7fffff)};
    for (const auto& a : cases) for (const auto& b : cases) for (float t : weights) {
        const Math::Vec4 expected = oracle(a, t, b);
        const Math::Vec4 actual = a.lerp(t, b);
        float wanted[4], got[4];
        std::memcpy(wanted, &expected, sizeof(wanted));
        std::memcpy(got, &actual, sizeof(got));
        for (unsigned i = 0; i != 4; ++i)
            check(bits(wanted[i]) == bits(got[i]),
                  "8007C0 x87 instruction oracle, PC24, unclamped interpolation");
        for (unsigned alias = 0; alias != 3; ++alias) {
            Math::Vec3 ea = {a.x, a.y, a.z}, eb = {b.x, b.y, b.z}, expectedSum = {};
            Math::Vec3 aa = ea, ab = eb, actualSum = {};
            Math::Vec3& wantedSum = alias == 1 ? ea : alias == 2 ? eb : expectedSum;
            Math::Vec3& gotSum = alias == 1 ? aa : alias == 2 ? ab : actualSum;
            sumOracle(wantedSum, ea, eb, t);
            gotSum.setScaledSum(aa, ab, t);
            float wantedParts[3], gotParts[3];
            std::memcpy(wantedParts, &wantedSum, sizeof(wantedParts));
            std::memcpy(gotParts, &gotSum, sizeof(gotParts));
            for (unsigned i = 0; i != 3; ++i)
                check(bits(wantedParts[i]) == bits(gotParts[i]),
                      "647CC0 x87 instruction oracle, PC24, prefill/alias/store boundaries");
        }
    }
    __asm__ volatile("fldcw %0" : : "m"(oldControl));
#endif
    std::printf("client value helpers: %u checks, %u failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
#endif
