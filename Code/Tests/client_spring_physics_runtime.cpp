// [TEMP] [CHOSEN, not recovered] Suspension force and brake observers; no content or devices.
// Production source: Physics/PhysicsSpring.cpp
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <list>
#include <map>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#define private public
#define protected public
#include "../BF2/Physics/PhysicsSpring.h"
#include "../BF2/Physics/ResponsePhysics.h"
#include "../BF2/Game/Objects/Game/Spring.h"
#include "../BF2/Game/Objects/Game/EngineBase.h"
#include "../BF2/Game/Objects/EngineTemplate.h"
#include "../BF2/Game/Objects/TemplateLeaves.h"
#undef protected
#undef private
#include "../BF2/Physics/BasicPhysicsSystem.h"
#include "../BF2/Physics/PhysicsNodeManager.h"
#include "../BF2/Game/Main/Game.h"
#include "../BF2/Core/ClassManager.h"
#include "../BF2/Core/Ids.h"
#include "../BF2/Scene/Object/BinTreeCuller.h"
#include "../BF2/Scene/Object/QuadTreeCuller.h"
#include "../BF2/Scene/Object/ObjectManager.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {
extern PhysicsNodeManager* physicsNodeManager;
} } }

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks, failures;
std::uint32_t bits(float value)
{ std::uint32_t result; std::memcpy(&result, &value, sizeof(result)); return result; }
float fromBits(std::uint32_t value)
{ float result; std::memcpy(&result, &value, sizeof(result)); return result; }
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)
// Same scene factory setup as deviation_scale_runtime.cpp; no game or devices.
struct Classes : ClassManager
{
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        std::abort();
    }
};
struct RootNode : PhysicsNode
{
    Vec3 arm = {}, reaction = {}, position = {};
    int getSleepiness() const override { return 10; }
    const Vec3& getAbsolutePosition() const override { return position; }
    void addAccelerationAtRelativePosition(const Vec3& at, const Vec3& acceleration) override
    { arm = at; reaction = acceleration; }
};
struct RootObject : Object
{
    RootObject() : Object(nullptr) {}
    Mat4 transform = Mat4::getIdentity();
    const Mat4& getAbsoluteTransformation() const override { return transform; }
};
struct SpringData : SpringTemplate
{
    void setPhysicsNodeComponent(IObject*) const override {} // only the fixture supplies a node
};
struct Wheel : Spring
{
    explicit Wheel(const SpringTemplate* t) : Spring(t) {}
    IObject* engine = nullptr;
    float radius = 0.5f;
    Vec3 position = {};
    Mat4 seated = Mat4::getZero();
    IObject* getEngine() const override { return engine; }
    float getPhysicBoundingRadius() const override { return radius; }
    const Vec3& getAbsolutePosition() const override { return position; }
    void setRelativeTransformation(const Mat4& m) override { seated = m; }
};
struct GearedEngine : EngineBase
{
    explicit GearedEngine(const EngineTemplate* t) : EngineBase(t) {}
    int type = 0x40;
    float gearRatio = 1.0f;
    bool extendedRatio = false;
    bf2x87::EngineValue ratioValue = 1.0f;
    mutable std::string calls;
    int getEngineType() override { return type; }
    bf2x87::EngineValue getGearRatio(int) const override
    { calls += "g"; return extendedRatio ? ratioValue : bf2x87::EngineValue(gearRatio); }
};
struct SpringNode : PhysicsSpring
{
    SpringNode(const SpringTemplate* t, const IObject* o) : PhysicsSpring(t, o) {}
    std::string* calls = nullptr;
    bool overrideRelative = false;
    Vec3 rpmPosition = {0.2f,0,0};
    const Vec3& getRelativePosition() const override
    { if (calls) *calls += "r"; return overrideRelative ? rpmPosition : PhysicsNode::getRelativePosition(); }
};
}
extern "C" int bf2ClientCheckMain(int, char**)
{
#if !DEDICATED
    setDedicated(true);
#endif
    classManager = new Classes;
    objectManager = new ObjectManager;
    physicsNodeManager = new PhysicsNodeManager;
    auto* physics = new BasicPhysicsSystem;
    basicPhysicsSystem = physics;
    physics->setGravity(-9.8199997f);
    auto* root = new RootObject;
    auto* rootNode = new RootNode;
    root->m_physicsNode = rootNode;
    rootNode->m_object = root;
    auto* data = new SpringData;
    data->m_physicsFlags = 0;
    data->setStrength(17.0f);
    data->setDamping(7.0f);
    data->m_rotateUV = true; // retain angle without attempting mesh rotation
    auto* wheel = new Wheel(data);
    wheel->m_parent = root;
    wheel->m_flags &= ~0x01000000u;
    auto* node = new SpringNode(data, wheel);
    node->m_object = wheel;
    node->m_relationToParentPosition = {0, 1, 0};
    wheel->m_physicsNode = node;
    node->updatePhysics(1.0f);
    // ELF 82AAB37..82AACAB; BF2.exe 684035..68412D: v=(new-old)/dt,
    // reaction=-(k*deflection+damping*v). BF2.exe multiplies gravity by BDD08DD2;
    // the ELF divides by C11D1EB8. This first case makes both k values exactly 17.
    CHECK(node->m_deflection.y == 1.0f);
    CHECK(rootNode->arm.y == 1.0f && rootNode->reaction.y == -24.0f);
    CHECK(rootNode->reaction.x == 0.0f && rootNode->reaction.z == 0.0f);
    CHECK(wheel->seated.m[13] == 1.0f && wheel->seated.m[0] == 1.0f);
    node->updatePhysics(1.0f);
    CHECK(rootNode->reaction.y == -17.0f); // steady deflection has no damping force

    // ELF 82AAB37..82AAB84 and 82AABCB..82AAC92: retained reciprocal and
    // difference give velocity 15 exactly after its store, then reaction -117.75.
    // The binary32 client policy rounds the reciprocal/difference first instead.
    node->m_deflection.y = 0.3f;
    wheel->position.y = 0.25f;
    node->updatePhysics(0.03f);
    std::uint32_t reactionBits;
    std::memcpy(&reactionBits, &rootNode->reaction.y, sizeof(reactionBits));
#if DEDICATED && !defined(_WIN32)
    CHECK(reactionBits == 0xc2eb8000u);
#else
    CHECK(reactionBits == 0xc2eb8001u);
#endif
    wheel->position.y = 0.0f;

    // BF2.exe 68409A / dedicated PE 62DF6E / ELF 82AABAB. Unlike -9.82,
    // this gravity distinguishes the reciprocal multiply from division under PC24.
    physics->setGravity(-9.81f);
    data->setDamping(0.0f);
    node->updatePhysics(1.0f);
#if DEDICATED && !defined(_WIN32)
    CHECK(bits(rootNode->reaction.y) == 0xc187dc8cu);
#else
    CHECK(bits(rootNode->reaction.y) == 0xc187dc8du);
#endif
    physics->setGravity(-9.82f);
    data->setDamping(7.0f);

    // BF2.exe 5A1710 / dedicated PE 5806A0 / ELF 82AA8CC..82AA93A.
    // PC24 needs each PE association; dedicated products/sums must stay wide.
    root->transform = Mat4::getZero();
    for (int i = 0; i < 3; ++i) {
        root->transform.m[i] = 16777216.0f;
        root->transform.m[4 + i] = 1.0f;
        root->transform.m[8 + i] = -16777216.0f;
    }
    node->m_relationToParentPosition = {1, 1, 1};
    node->updatePhysics(1.0f);
    CHECK(rootNode->arm.x == 1.0f && rootNode->arm.y == 1.0f && rootNode->arm.z == 1.0f);
    root->transform = Mat4::getIdentity();
    node->m_relationToParentPosition = {0, 1, 0};

    wheel->radius = std::numeric_limits<float>::quiet_NaN();
    CHECK(std::isnan(node->getWheelRadius())); // unordered is retained in all three images
    wheel->radius = -1.0f;
    CHECK(node->getWheelRadius() == 0.1f);
    wheel->radius = 0.5f;

    auto* engineData = new EngineTemplate;
    engineData->m_physicsFlags = 0;
    auto* engine = new GearedEngine(engineData);
    node->calls = &engine->calls;
    wheel->engine = engine;
    engine->m_byte1DC = true;
    engine->m_soundInput = 0.0f;
    auto* contact = new ResponsePhysics;
    contact->setPermanentGrip(8);
    wheel->m_responsePhysics = contact;
    node->m_wheelSpin = 0.2f;
    // ELF 82AAD40..82AAD90 / BF2.exe 6841E6..684210: test scaled spin, not its input.
    // 0.2 * .99 * (.01 * 30 * .9) = .05346 < .1, hence zero.
    node->updatePhysics(0.01f);
    CHECK(node->m_wheelSpin == 0.0f);
    node->m_wheelSpin = -0.2f;
    node->updatePhysics(0.01f);
    CHECK(node->m_wheelSpin == 0.0f);
    node->m_wheelSpin = 0.5f;
    node->updatePhysics(0.01f);
    CHECK(std::fabs(node->m_wheelSpin - 0.13365f) < 0.000001f);
    // PC24 BF2.exe 6841E6..6841F7 => 3DD85831; ELF association at PC24
    // would give 3DD85832. Both dedicated listings also store 3DD85831.
    node->m_wheelSpin = 0.247000009f;
    engine->calls.clear();
    node->updatePhysics(0.0160000008f);
    CHECK(bits(node->m_wheelSpin) == 0x3dd85831u);
#if !DEDICATED || defined(_WIN32)
    CHECK(engine->calls == "rg"); // RPM input is read before getGearRatio
#else
    CHECK(engine->calls == "gr");
#endif
    // Listing stores: numerator in every image, ratio only in ELF, driven only
    // in dedicated PE. Spilling either extra dedicated intermediate gives 3F079AEB.
    engine->m_byte1DC = false;
    engineData->m_differential = fromBits(0x3f191687u);
    engine->gearRatio = fromBits(0x3ebd70a4u);
    engine->m_input = fromBits(0x3f2147aeu);
    engine->m_soundInput = fromBits(0x3e947ae1u);
    node->m_wheelSpin = 0.5f; // after .99 friction: 0.495f
    node->updatePhysics(fromBits(0x3c54fdf4u));
    CHECK(bits(node->m_wheelSpin) == 0x3f079aecu);
    // Same listing, with a case that differs from the entirely binary32 blend.
    engineData->m_differential = fromBits(0x3f0bc6a8u);
    node->m_wheelSpin = 0.5f;
    node->updatePhysics(fromBits(0x3c54fdf4u));
#if DEDICATED
    CHECK(bits(node->m_wheelSpin) == 0x3f06b539u);
#else
    CHECK(bits(node->m_wheelSpin) == 0x3f06b53au);
#endif
    // ELF 82AADEB consumes the retained differential return; PEs spill it.
    // The virtual ratio observer also supplies an unspilled interpolation result.
    engineData->m_engineType=0x46;
    engine->extendedRatio=true; node->overrideRelative=true;
    const float returnStep=1.0f/30.0f;
    for (int i=0; i!=64; ++i) {
        engine->m_input=0.31917f+i*0.001731f; engine->m_float1D4=0.21739f+i*0.000719f;
        engine->m_soundInput=1.0f;
        engine->ratioValue=bf2x87::mul(0.731917f+i*0.001917f,1.2f);
        auto rpm=bf2x87::mul(bf2x87::sub(1.0f,bf2x87::mul(1.5f,engine->m_float1D4)),engine->m_input);
        const float numerator=bf2x87::store(bf2x87::mul(3.5f,engineData->m_differential));
        auto ratio=bf2x87::div(numerator,bf2x87::engineRegister(engine->ratioValue));
#if !DEDICATED || defined(_WIN32)
        rpm=bf2x87::wide(bf2x87::store(rpm));
#else
        ratio=bf2x87::wide(bf2x87::store(ratio));
#endif
        const float oldSpin=0.99f*0.5f;
        auto driven=bf2x87::add(bf2x87::mul(bf2x87::mul(rpm,ratio),engine->m_soundInput),
            bf2x87::mul(bf2x87::sub(1.0f,engine->m_soundInput),oldSpin));
#if DEDICATED && defined(_WIN32)
        driven=bf2x87::wide(bf2x87::store(driven));
#endif
        // ELF 82AB746 seeds wheel-inertia with binary32 0x3DCCCCCD.
        float expected=bf2x87::store(bf2x87::add(bf2x87::mul(bf2x87::sub(driven,oldSpin),
            bf2x87::mul(bf2x87::mul(returnStep,30.0f),0.1f)),oldSpin));
#if DEDICATED && !defined(_WIN32)
        // ELF 82AADC3..82AADEB and its final blend, rounded at 64-bit precision:
        // spilling the gear return gives 3EFCA880; spilling RPM gives 3EFCE67E.
        if (i==28) expected=fromBits(0x3efca87fu);
        if (i==57) expected=fromBits(0x3efce67fu);
#endif
        node->m_wheelSpin=0.5f;
        node->updatePhysics(returnStep);
        CHECK(bits(node->m_wheelSpin)==bits(expected));
    }
    engine->extendedRatio=false; node->overrideRelative=false; engineData->m_engineType=1;
    node->m_wheelSpin = std::numeric_limits<float>::quiet_NaN();
    node->updatePhysics(0.01f);
    CHECK(std::isnan(node->m_wheelSpin));
    // ELF 82AACD6 / BF2.exe 684154 / dedicated PE 62E00E test signed AL.
    // NewCar2 (the ATV engine) takes wheel2 friction and bypasses old gearing/braking.
    engine->type = 0xc2;
    node->m_wheelSpin = 0.2f;
    node->updatePhysics(0.01f);
    CHECK(node->m_wheelSpin == 0.2f);
    // rotateWheel's FST keeps the register value for both limits. In dedicated
    // images pi-2^-26 is below the limit although its float spill equals pi.
    node->m_wheelAngle = 3.1415927f;
    node->rotateWheel(-std::ldexp(1.0f, -26), 1.0f);
#if DEDICATED
    CHECK(bits(node->m_wheelAngle) == 0x40490fdbu);
#else
    CHECK(bits(node->m_wheelAngle) == 0xc0490fdbu);
#endif
    node->m_wheelAngle = -3.1415927f;
    node->rotateWheel(std::ldexp(1.0f, -26), 1.0f);
#if DEDICATED
    CHECK(bits(node->m_wheelAngle) == 0xc0490fdbu);
#else
    CHECK(bits(node->m_wheelAngle) == 0x40490fdbu);
#endif
    node->m_wheelAngle = 0.0f;
    node->rotateWheel(12.566371f, 1.0f);
    CHECK(bits(node->m_wheelAngle) == 0x40c90fdbu); // one wrap, not modulo 2*pi
    std::printf("spring physics: %d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
