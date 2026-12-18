// [TEMP] [CHOSEN, not recovered] Device-free wheel placement/contact observers.
// Production source: Physics/ResponsePhysics.cpp
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <limits>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#define private public
#define protected public
#include "../BF2/Physics/PhysicsSpring.h"
#include "../BF2/Physics/ResponsePhysics.h"
#include "../BF2/Game/Objects/Game/Spring.h"
#include "../BF2/Game/Objects/Game/EngineBase.h"
#include "../BF2/Game/Objects/Game/CarEngine.h"
#include "../BF2/Game/Objects/Game/Engine.h"
#include "../BF2/Game/Objects/TemplateLeaves.h"
#include "../BF2/Game/Objects/EngineTemplate.h"
#include "../BF2/Game/Objects/Visual/LightSource.h"
#include "../BF2/Game/Objects/Visual/LightSourceTemplate.h"
#undef protected
#undef private
#include "../BF2/Physics/BasicPhysicsSystem.h"
#include "../BF2/Physics/PhysicsNodeManager.h"
#include "../BF2/Game/Main/Game.h"
#include "../BF2/Core/ClassManager.h"
#include "../BF2/Core/ConsoleObjectMacro.h"
#include "../BF2/Core/EventManager.h"
#include "../BF2/Core/Ids.h"
#include "../BF2/Scene/Object/BinTreeCuller.h"
#include "../BF2/Scene/Object/QuadTreeCuller.h"
#include "../BF2/Scene/Object/ObjectManager.h"
#include "../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../BF2/Game/Objects/Base/SimpleObjectTemplate.h"
#include "../BF2/Physics/MaterialManager.h"
#include "../BF2/Sound/NullSound.h"
#include "server_flag_observer.h"
#include "drivetrain_observers.h"
#include "wheel_listing.h"
#include "wheel_goldens.h"
#include <type_traits>

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {
extern PhysicsNodeManager* physicsNodeManager;
extern IBase* materialManager;
extern IBase* heightmapCluster;
float computeWheelSpeed(float, float, float, float, float);
}
} }
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks, failures;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)
bool close(float a, float b) { return std::fabs(a - b) < 0.000001f; }
std::uint32_t bits(float value)
{ std::uint32_t result; std::memcpy(&result, &value, sizeof(result)); return result; }
float fromBits(std::uint32_t value)
{ float result; std::memcpy(&result, &value, sizeof(result)); return result; }
#if !DEDICATED
static_assert(std::is_same<bf2x87::EngineValue, float>::value, "Client engine getters return float");
constexpr unsigned goldenPrecision=24;
#elif defined(_WIN32)
constexpr unsigned goldenPrecision=53;
#else
constexpr unsigned goldenPrecision=64;
#endif
Vec3 goldenVector(const unsigned* v) { return {fromBits(v[0]),fromBits(v[1]),fromBits(v[2])}; }
bool goldenScalar(float v, unsigned expected)
{
    // NaN payloads and zero signs are not modeled by the rational emulator.
    const bool same=(expected&0x7fffffff)>0x7f800000 ? std::isnan(v) :
        !(expected&0x7fffffff) ? v==0 : bits(v)==expected;
    if (!same) std::fprintf(stderr,"instruction golden PC%u actual %08x expected %08x\n",
        goldenPrecision,bits(v),expected);
    return same;
}
bool goldenMatch(Vec3 v, const unsigned* expected)
{
    const auto sameWord=[](float a,unsigned word) {
        return (word&0x7fffffff)>0x7f800000 ? std::isnan(a) : bits(a)==word;
    };
    const bool same=sameWord(v.x,expected[0]) && sameWord(v.y,expected[1]) && sameWord(v.z,expected[2]);
    if (!same) std::fprintf(stderr,"golden vector actual %08x/%08x/%08x expected %08x/%08x/%08x\n",
        bits(v.x),bits(v.y),bits(v.z),expected[0],expected[1],expected[2]);
    return same;
}
// Same scene factory setup as client_spring_physics_runtime.cpp; no game or devices.
struct Classes : ClassManager
{
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        std::abort();
    }
};
struct Root : Object
{
    explicit Root(const IObjectTemplate* data=nullptr) : Object(data) {}
    IPlayerControlObject* sprint=nullptr;
    void* queryInterface(unsigned iid) const override
    { return iid==IID_IPlayerControlObject && sprint?sprint:Object::queryInterface(iid); }
};
struct RootNode : PhysicsNode
{
    Vec3 reaction = {}, friction = {}, frictionPoint = {};
    unsigned frictionCalls = 0, wakeCalls = 0;
    Vec3 velocity = {};
    Vec3 sprintLinear={}, sprintRotational={};
    Vec3 propulsion={};
    void setIsAwake() override { ++wakeCalls; }
    int getSleepiness() const override { return 10; }
    float getMass() const override { return 500.0f; }
    const Vec3& getPositionalSpeed() const override { return velocity; }
    void addAccelerationAtRelativePosition(const Vec3&, const Vec3& value) override
    { reaction = value; }
    void addAccelerationAtAbsolutePosition(const Vec3&, const Vec3& value) override
    { propulsion = value; }
    void addFrictionAtAbsolutePosition(const Vec3& point, const Vec3& value) override
    { frictionPoint = point; friction = value; ++frictionCalls; }
    void addPositionalAccelerationToRootParent(const Vec3& value) override { sprintLinear=value; }
    void addRotationalAccelerationAtAbsolutePosition(const Vec3&,const Vec3& value) override { sprintRotational=value; }
};
struct SpringData : SpringTemplate
{
    void setPhysicsNodeComponent(IObject*) const override {} // fixture attaches its own observer
};
struct Wheel : Spring
{
    explicit Wheel(const SpringTemplate* data) : Spring(data) {}
    IObject* engine = nullptr;
    IObject* getEngine() const override { return engine; }
    float radius = 0.5f;
    float getPhysicBoundingRadius() const override { return radius; }
};
struct WheelEngine : EngineBase
{
    explicit WheelEngine(const EngineTemplate* data) : EngineBase(data) {}
    float torque = 0, ratio = 1;
    int getEngineType() override { return 0xc2; }
    bf2x87::EngineValue getCurrentTorque() const override { return bf2x87::wide(torque); }
    bf2x87::EngineValue getGearRatio(int) const override { return bf2x87::wide(ratio); }
};
struct FeedbackEngine : Engine
{
    explicit FeedbackEngine(const EngineTemplate* data) : Engine(data) {}
    bf2x87::EngineValue getCurrentRatio() const override { return 1; }
    bf2x87::EngineValue getCurrentTorque() const override { return 1; }
};
struct TrackedEngine : Engine
{
    explicit TrackedEngine(const EngineTemplate* data) : Engine(data) {}
    bf2x87::EngineValue getGearRatio(int gear) const override { return m_template->getGearRatio(gear); }
};
struct TickEngine : CarEngine
{
    explicit TickEngine(const EngineTemplate* data) : CarEngine(data) {}
    bool observeFrame=false;
    bool observeCalls=false;
    mutable std::string calls;
    Mat4 frame=Mat4::getIdentity();
    const Mat4& getAbsoluteTransformation() const override
    { return observeFrame?frame:CarEngine::getAbsoluteTransformation(); }
    bf2x87::EngineValue getGearRatio(int gear) const override
    { if (observeCalls) calls+=char('0'+gear); return CarEngine::getGearRatio(gear); }
    bf2x87::EngineValue getCurrentTorque() const override
    { if (observeCalls) calls+='t'; return CarEngine::getCurrentTorque(); }
};
struct SpringPosition : PhysicsSpring
{
    SpringPosition(const SpringTemplate* data, IObject* object) : PhysicsSpring(data,object) {}
    Vec3 position = {};
    const Vec3& getAbsolutePosition() const override { return position; }
    void setAbsolutePosition(const Vec3& value) override { position=value; }
};
struct HullNode : RootNode
{
    Vec3 position = {};
    std::vector<Vec3> impulses;
    const Vec3& getAbsolutePosition() const override { return position; }
    void setAbsolutePosition(const Vec3& value) override { position=value; }
    void addRelativeImpulse(const Vec3&,const Vec3& value) override { impulses.push_back(value); }
    bool getShouldGravityCompensateOnContact() const override { return false; }
};
struct SoundPosition : NullSound
{
    unsigned flags=0, calls=0;
    Vec3 at={};
    void setSoundFlags(unsigned value) override { flags=value; }
    void playAt(const Vec3& value,int count) override { at=value; ++calls; CHECK(count==1); }
};
struct ContactMaterials : MaterialManager
{
    SoundPosition sound;
    void* getSound(unsigned,unsigned,int,bool) override { return &sound; }
    void* getEffectTemplate(unsigned,unsigned,int) override { return nullptr; }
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
    physics->setGravity(-9.82f);
    auto* root = new Root;
    auto* rootNode = new RootNode;
    root->m_physicsNode = rootNode;
    rootNode->m_object = root;
    root->setAbsolutePosition({10, 2, 20});
    auto* data = new SpringData;
    data->m_physicsFlags = 0;
    data->m_rotateUV = true;
    data->setStrength(17.0f);
    data->setDamping(7.0f);
    auto* wheel = new Wheel(data);
    wheel->setParent(root);
    // Object::addChild clears the absolute-only bit after setParent; the fixture
    // installs this small hierarchy directly, without the response-list manager.
    wheel->updateFlags(0, 0x8000u);
    wheel->setRelativePosition({0.5f, -0.43f, -0.6f});
    auto* node = new PhysicsSpring(data, wheel);
    node->m_object = wheel;
    wheel->m_physicsNode = node;
    node->setRelationToParentPosition(wheel->getRelativePosition());
    auto* response = new ResponsePhysics;
    response->setObject(wheel);
    wheel->m_responsePhysics = response;

    // BF2.exe 683F8F..68402F / dedicated PE 62DE8E..62DF17 / ELF
    // 82AAA64..82AAB31: identity at the authored anchor, with no rest-length subtraction.
    node->updatePhysics(1.0f);
    CHECK(close(wheel->getAbsolutePosition().y, 1.57f));
    CHECK(close(wheel->getRelativePosition().x, 0.5f));
    CHECK(close(wheel->getRelativePosition().z, -0.6f));
    CHECK(close(node->m_deflection.y, 0.0f));

    auto contact = [&](float penetration, float rootCorrection) {
        response->m_contactCount = 1;
        response->m_averageNormal = {0, 1, 0};
        response->m_positionalAdjusts = {0, penetration, 0};
        response->m_rootPositionalAdjusts = {0, rootCorrection, 0};
        response->solveImpulse(node);
    };
    // BF2.exe 6E6D48..6E6E4E / dedicated PE 69AFA8..69B0AE / ELF
    // 836671B..8366814: project (wheel correction - root correction), clamp [0,1].
    contact(0.75f, 0.25f);
    CHECK(close(wheel->getAbsolutePosition().y, 2.07f));
    CHECK(close(wheel->getRelativePosition().y, 0.07f));
    CHECK(response->m_positionalAdjusts.y == 0.0f && response->m_rootPositionalAdjusts.y == 0.0f);
    node->updatePhysics(1.0f);
    CHECK(close(node->m_deflection.y, -0.5f));
    CHECK(close(wheel->getAbsolutePosition().y, 1.57f));
    CHECK(close(rootNode->reaction.y, 12.0f)); // -(17 * -.5 + 7 * -.5)

    contact(2.0f, 0.0f);
    CHECK(close(wheel->getAbsolutePosition().y, 2.57f)); // upper travel bound is one
    node->updatePhysics(1.0f);
    CHECK(close(node->m_deflection.y, -1.0f));
    contact(0.25f, 0.75f);
    CHECK(close(wheel->getAbsolutePosition().y, 1.57f)); // negative projection contributes zero
    node->updatePhysics(1.0f);
    CHECK(close(node->m_deflection.y, 0.0f)); // no deflection filter between ticks

    // BF2.exe 683C00 / dedicated PE 62DB20 / ELF 82AB340:
    // sleep preserves the last deflection as relation - inverse * deflection.
    node->m_deflection = {0, -0.5f, 0};
    wheel->updateFlags(0x800u, 0);
    node->setSleepiness(0);
    CHECK(close(wheel->getRelativePosition().y, 0.07f));
    CHECK(close(wheel->getVisualAbsoluteTransformation().m[13], 2.07f));
    CHECK(node->m_deflection.y == -0.5f);

    // BF2.exe 6E3E10 / dedicated PE 698A40 / ELF 836B3C0, read in full.
    // PE: retained 1/inertia for drive, stored reciprocal for resistance, stored next speed.
    // ELF: divide both torques by inertia, retaining next speed and resistance in registers.
    CHECK(bits(computeWheelSpeed(fromBits(0xbff69284u), fromBits(0x4451c6b2u),
        100.0f, fromBits(0x4253c130u), fromBits(0x3d088889u))) == 0xbfaae244u);
    CHECK(computeWheelSpeed(1, 0, 4, 2, 1) == 0.0f);
    CHECK(bits(computeWheelSpeed(-1, 0, 4, 2, 1)) == 0x80000000u);
    CHECK(computeWheelSpeed(0, 12, 2, 2, 1) == 5.0f);
    CHECK(computeWheelSpeed(0, -12, 2, 2, 1) == -5.0f);
    CHECK(computeWheelSpeed(1, 0, -2, 2, 1) == 2.0f);
    const float nanSpeed = computeWheelSpeed(std::numeric_limits<float>::quiet_NaN(), 0, 1, 1, 1);
    const float zeroInertia = computeWheelSpeed(0, 1, 0, 0, 1);
#if DEDICATED && !defined(_WIN32)
    // ELF FUCOMI/FCMOVBE selects zero for unordered magnitude. PE retains NaN instead.
    CHECK(nanSpeed == 0.0f);
    CHECK(zeroInertia == 0.0f);
#else
    CHECK(std::isnan(nanSpeed));
    CHECK(std::isnan(zeroInertia));
#endif
    // EngineTemplate: BF2.exe 651FE0..652356 / dedicated PE 60A410 /
    // ELF 82A3CE0. These are the literal stores, independent of authored ATV overrides.
    auto* defaults = new EngineTemplate;
    CHECK(defaults->m_distributionA.m_field00 == 0x3f800000
        && defaults->m_distributionB.m_field00 == 0x3f800000);
    CHECK(defaults->m_noPropellerEffectAtSpeed == 100.0f);
#if !DEDICATED || defined(_WIN32)
    CHECK(bits(defaults->m_newCar2WheelInertia) == 0x41440520u);
#else
    CHECK(bits(defaults->m_newCar2WheelInertia) == 0x4144051fu);
#endif
    CHECK(defaults->m_newCar2MinRpm == 1000 && defaults->m_newCar2MaxRpm == 4000);
    CHECK(!defaults->m_newCar2UseClutchedTorque);
    CHECK(defaults->m_newCar2EngineFeedbackMod == 0.2f);
    CHECK(defaults->m_newCar2BrakeTorque == 2000 && defaults->m_newCar2EngineBrakeTorque == 0);
    CHECK(defaults->m_newCar2FrictionTorque == 100 && defaults->m_newCar2FrictionMod == 1);
    CHECK(defaults->m_newCar2SlopeTorqueMod == 1);
    CHECK(defaults->m_newCar2WheelLongFrictionMod == 1 && defaults->m_newCar2WheelLongDriveFrictionMod == 1.5f);
    CHECK(defaults->m_newCar2WheelLongPeakAt == 0.1f && defaults->m_newCar2WheelLongMinDynamicFriction == 0.7f
        && defaults->m_newCar2WheelLongScale == 0.1f);
    CHECK(defaults->m_newCar2WheelLatFrictionMod == 2 && defaults->m_newCar2WheelLatDriveFrictionMod == 0.5f);
    CHECK(defaults->m_newCar2WheelLatPeakAt == 0.1f && defaults->m_newCar2WheelLatMinDynamicFriction == 0.7f
        && defaults->m_newCar2WheelLatScale == 0.1f);

    // BF2.exe 6E54D0 -> 6E4D90 / dedicated PE 699FC0 -> 699880 /
    // ELF 836C3D0 -> 836B4A0: the signed-low-byte engine gate delegates to NewCar2.
    // With zero torque/resistance and matching wheel/tangent speed, slip and friction
    // are zero. The wheel keeps angular speed 1 and contributes one 3.5 * 60/(2*pi) RPM.
    defaults->m_physicsFlags = 0;
    defaults->m_differential = 1;
    defaults->m_newCar2FrictionTorque = 0;
    defaults->m_newCar2WheelInertia = 25;
    auto* engine = new WheelEngine(defaults);
    engine->m_rotationInput = {0, 0, 1};
    engine->m_gear = 1;
    engine->m_byte1DC = false;
    wheel->engine = engine;
    response->setPermanentGrip(8);
    node->m_wheelSpin = 1;
    response->m_grip = 8;
    response->m_contactCount = 1;
    response->m_averageNormal = {0, 1, 0};
    response->m_averageSpeed = {0, 0, 0.5f};
    response->m_averagePosition = {0, -0.5f, 0};
    response->addFriction(node);
    CHECK(node->m_wheelSpin == 1.0f);
    CHECK(engine->m_dword1F0 == 1 && close(engine->m_dword1EC, 33.42253875732421875f));
    CHECK(rootNode->frictionCalls == 1 && rootNode->friction.x == 0 && rootNode->friction.y == 0
        && rootNode->friction.z == 0);
    CHECK(rootNode->wakeCalls == 1);
    CHECK(close(rootNode->frictionPoint.y, wheel->getAbsolutePosition().y - 0.5f));
    CHECK(response->m_contactCount == 0 && response->m_averageNormal.y == 0
        && response->m_averageSpeed.z == 0 && response->m_averagePosition.y == 0);

    // Listing-derived non-exact operands exercise all three feedback products, both
    // wheel-speed calls, gravity, slope, drive and RPM chains. The replay's stores
    // and operation orders come from the addresses in wheel_listing.h.
    std::uint32_t samples=0x81f493abu;
    const auto sample=[&](float low,float high) {
        samples=samples*1664525u+1013904223u;
        return low+(high-low)*(fromBits(0x3f800000u|(samples>>9))-1.0f);
    };
    for (int i = 0; i != 4096; ++i)
    {
        wheel_listing::Input input = {
            {sample(-0.4f,0.4f),sample(0.3f,0.9f),sample(-0.4f,0.4f)},
            {sample(-3,3),sample(-3,3),sample(-3,3)},
            {sample(-1,1),sample(-1,1),sample(-1,1)},
            {sample(-1,1),sample(-1,1),sample(-1,1)},
            sample(-15,-5),500.0f,sample(10,2000),sample(0.1f,5),sample(0.1f,5),
            sample(0.5f,40),sample(0,50),sample(0.01f,5),sample(0,1),sample(0.3f,2),sample(0.1f,2),
            i & 1 ? sample(0.1f,30) : 4000.0f,sample(0.1f,20)};
        const wheel_listing::Output expected = wheel_listing::driven(input);
        Mat4 transform = root->getAbsoluteTransformation();
        transform.m[0]=input.right.x; transform.m[1]=input.right.y; transform.m[2]=input.right.z;
        transform.m[8]=input.forward.x; transform.m[9]=input.forward.y; transform.m[10]=input.forward.z;
        root->setAbsoluteTransformation(transform);
        physics->setGravity(input.gravity);
        engine->torque=input.torque; engine->ratio=input.gear; engine->m_gear=2;
        engine->m_dword1EC=0; engine->m_dword1F0=0;
        defaults->m_differential=input.differential;
        defaults->m_newCar2WheelInertia=input.inertia;
        defaults->m_newCar2FrictionTorque=input.resistance;
        defaults->m_newCar2EngineFeedbackMod=input.feedback;
        defaults->m_newCar2SlopeTorqueMod=input.slopeMod;
        defaults->m_newCar2FrictionMod=input.frictionMod;
        defaults->m_newCar2MaxRpm=input.maxRpm;
        response->m_averageNormal=input.normal; response->m_averageSpeed=input.speed;
        response->m_averageFriction=input.material; response->m_averagePosition={0,0,0};
        response->m_grip=8; response->m_contactCount=1; node->m_wheelSpin=input.spin;
        response->addFrictionNew(node);
        CHECK(bits(node->m_wheelSpin)==bits(expected.spin));
        CHECK(bits(engine->m_dword1EC)==bits(expected.rpm));
        CHECK(bits(rootNode->friction.x)==bits(expected.impulse.x));
        CHECK(bits(rootNode->friction.y)==bits(expected.impulse.y));
        CHECK(bits(rootNode->friction.z)==bits(expected.impulse.z));
        // Direct helper comparison isolates the non-driven multipliers too.
        for (bool driven : {false,true}) {
            response->m_averageNormal=input.normal;
            Vec3 actual;
            response->computeFriction(&actual,nullptr,nullptr,defaults,input.speed,0,
                input.forward,input.right,driven);
            const Vec3 wanted=wheel_listing::friction(input.speed,input.normal,input.forward,
                input.right,input.material,driven);
            CHECK(bits(actual.x)==bits(wanted.x) && bits(actual.y)==bits(wanted.y) && bits(actual.z)==bits(wanted.z));
        }
        if (i<64) for (int mode=0; mode!=3; ++mode) {
            const Mat4& t=node->getAbsoluteTransformation();
            const auto wanted=wheel_listing::nonDriven(input,{t.m[0],t.m[1],t.m[2]},mode);
            response->setPermanentGrip(mode==2?0x80:8);
            response->m_grip=mode==1?4:0;
            response->m_averageNormal=input.normal; response->m_averageSpeed=input.speed;
            response->m_contactCount=1; node->m_wheelSpin=input.spin;
            response->addFrictionNew(node);
            CHECK(bits(node->m_wheelSpin)==bits(wanted.spin));
            CHECK(bits(rootNode->friction.x)==bits(wanted.impulse.x) &&
                bits(rootNode->friction.y)==bits(wanted.impulse.y) && bits(rootNode->friction.z)==bits(wanted.impulse.z));
            response->setPermanentGrip(8);
        }
    }
    // Fixed vectors use exact rational instruction emulation, independently of wheel_listing.h.
    // The cancellation vector keeps all three feedback FMULs inexact at PC64;
    // (y+x)+z retains the small z term which (z+y)+x loses (ELF 836BBF0..836BC09).
    for (const auto& q : wheel_goldens::driven) if (q.precision==goldenPrecision) {
        Mat4 t=Mat4::getIdentity();
        const Vec3 f=goldenVector(q.input+6), r=goldenVector(q.input+9);
        t.m[0]=r.x; t.m[1]=r.y; t.m[2]=r.z;
        t.m[8]=f.x; t.m[9]=f.y; t.m[10]=f.z;
        root->setAbsoluteTransformation(t);
        physics->setGravity(fromBits(q.input[12]));
        engine->torque=fromBits(q.input[14]); engine->ratio=fromBits(q.input[15]);
        wheel->radius=fromBits(q.input[25]); engine->m_dword1EC=fromBits(q.input[26]);
        engine->m_rotationInput.z=fromBits(q.input[27]); engine->m_byte1DC=fromBits(q.input[28])!=0;
        defaults->m_newCar2EngineBrakeTorque=fromBits(q.input[29]);
        defaults->m_newCar2BrakeTorque=fromBits(q.input[30]);
        engine->m_gear=static_cast<int>(fromBits(q.input[31]));
        engine->m_dword1F0=0;
        defaults->m_differential=fromBits(q.input[16]);
        defaults->m_newCar2WheelInertia=fromBits(q.input[17]);
        defaults->m_newCar2FrictionTorque=fromBits(q.input[18]);
        defaults->m_newCar2EngineFeedbackMod=fromBits(q.input[19]);
        defaults->m_newCar2SlopeTorqueMod=fromBits(q.input[20]);
        defaults->m_newCar2FrictionMod=fromBits(q.input[21]);
        defaults->m_newCar2MaxRpm=fromBits(q.input[23]);
        response->setPermanentGrip(8); response->m_grip=8; response->m_contactCount=1;
        response->m_averageNormal=goldenVector(q.input);
        response->m_averageSpeed=goldenVector(q.input+3);
        response->m_averageFriction=fromBits(q.input[22]);
        node->m_wheelSpin=fromBits(q.input[24]);
        response->addFrictionNew(node);
        CHECK(goldenScalar(node->m_wheelSpin,q.output[0]));
        CHECK(goldenScalar(engine->m_dword1EC,q.output[1]));
        CHECK(goldenScalar(rootNode->friction.x,q.output[2]));
        CHECK(goldenScalar(rootNode->friction.y,q.output[3]));
        CHECK(goldenScalar(rootNode->friction.z,q.output[4]));
    }
    wheel->radius=0.5f;
    engine->m_gear=2; engine->m_rotationInput.z=1; engine->m_byte1DC=false;
    for (const auto& q : wheel_goldens::head) if (q.precision==goldenPrecision) {
        Mat4 t=Mat4::getIdentity(); root->setAbsoluteTransformation(t);
        response->setPermanentGrip(8); response->m_grip=0; response->m_contactCount=1;
        response->m_averageSpeed=goldenVector(q.input);
        response->m_averageNormal=goldenVector(q.input+3);
        response->m_averageFriction=1; physics->setGravity(fromBits(q.input[6]));
        response->addFrictionNew(node);
        CHECK(goldenMatch(rootNode->friction,q.output));
    }
    for (const auto& q : wheel_goldens::drive) if (q.precision==goldenPrecision) {
        response->m_averageNormal=goldenVector(q.input+3);
        response->m_averageFriction=fromBits(q.input[12]);
        Vec3 actual;
        response->computeFriction(&actual,nullptr,nullptr,defaults,goldenVector(q.input),0,
            goldenVector(q.input+6),goldenVector(q.input+9),true);
        CHECK(goldenMatch(actual,q.output));
    }
    for (const auto& q : wheel_goldens::lateral) if (q.precision==goldenPrecision) {
        Mat4 t=Mat4::getIdentity();
        const Vec3 f=goldenVector(q.input+6), r=goldenVector(q.input+9);
        t.m[0]=r.x; t.m[1]=r.y; t.m[2]=r.z;
        t.m[8]=f.x; t.m[9]=f.y; t.m[10]=f.z;
        root->setAbsoluteTransformation(t);
        wheel->setRelativeTransformation(Mat4::getIdentity());
        response->m_averageNormal=goldenVector(q.input);
        response->m_averageSpeed=goldenVector(q.input+3);
        response->m_averageFriction=1; response->m_contactCount=1;
        physics->setGravity(fromBits(q.input[12])); wheel->radius=fromBits(q.input[13]);
        const bool gripping=fromBits(q.input[14])==4;
        response->m_grip=gripping?4:0; response->setPermanentGrip(gripping?8:0x80);
        response->addFrictionNew(node);
        CHECK(goldenScalar(node->m_wheelSpin,q.output[0]));
        CHECK(goldenScalar(rootNode->friction.x,q.output[1]));
        CHECK(goldenScalar(rootNode->friction.y,q.output[2]));
        CHECK(goldenScalar(rootNode->friction.z,q.output[3]));
    }
    wheel->radius=0.5f; response->setPermanentGrip(8);
    // BF2.exe 5CA303 JP / ELF 836B5A8,836B77C,836C0A8,836C18D JB:
    // unordered normal lengths project instead of replacing the projection with zero.
    for (int which=0; which!=2; ++which) {
        Mat4 t=Mat4::getIdentity();
        if (which) t.m[0]=std::numeric_limits<float>::quiet_NaN();
        wheel->setRelativeTransformation(t);
        response->m_averageNormal=which?Vec3{0,1,0}:Vec3{std::numeric_limits<float>::quiet_NaN(),1,0};
        response->m_averageSpeed={1,2,3}; response->m_grip=4; response->m_contactCount=1;
        response->addFrictionNew(node);
        CHECK(std::isnan(node->m_wheelSpin));
    }
    wheel->setRelativeTransformation(Mat4::getIdentity());
    // Friction helper unordered selects: PE floors a NaN normal's y to zero;
    // ELF retains it. For NaN slip the curve's unordered floor instead selects
    // minDynamic in ELF (then its zero sign yields zero), while PE retains NaN.
    Vec3 unorderedFriction;
    response->m_averageFriction=1;
    response->m_averageNormal={0,std::numeric_limits<float>::quiet_NaN(),0};
    response->computeFriction(&unorderedFriction,nullptr,nullptr,defaults,{0.3f,0.7f,0.9f},0,{1,0,0},{0,0,1},false);
#if !DEDICATED || defined(_WIN32)
    CHECK(unorderedFriction.x==0 && unorderedFriction.y==0 && unorderedFriction.z==0);
#else
    CHECK(std::isnan(unorderedFriction.x) && std::isnan(unorderedFriction.y) && std::isnan(unorderedFriction.z));
#endif
    response->m_averageNormal={0,1,0};
    response->computeFriction(&unorderedFriction,nullptr,nullptr,defaults,
        {std::numeric_limits<float>::quiet_NaN(),1,0},0,{1,0,0},{0,0,1},false);
#if !DEDICATED || defined(_WIN32)
    CHECK(std::isnan(unorderedFriction.x) && std::isnan(unorderedFriction.y) && std::isnan(unorderedFriction.z));
#else
    CHECK(unorderedFriction.x==0 && unorderedFriction.y==0 && unorderedFriction.z==0);
#endif
    // A NaN gear produces an unordered RPM. All images accept it instead of the
    // ordered wrong-direction rejection (PE 699D0A..699D2F / ELF 836BD0B..836BD1F).
    engine->ratio=std::numeric_limits<float>::quiet_NaN();
    response->m_grip=8; response->m_contactCount=1;
    response->m_averageNormal={0,1,0}; response->m_averageSpeed={0,0,0};
    response->addFrictionNew(node);
    CHECK(std::isnan(engine->m_dword1EC));
#if DEDICATED && !defined(_WIN32)
    CHECK(node->m_wheelSpin==0); // ELF wheel-speed unordered magnitude selects zero before the NaN RPM factor.
#else
    CHECK(std::isnan(node->m_wheelSpin));
#endif
    engine->ratio=1;
    for (int gear : {0,2}) {
        engine->m_gear=gear; engine->m_dword1EC=0;
        node->m_wheelSpin=std::numeric_limits<float>::quiet_NaN();
        response->m_grip=8; response->m_averageNormal={0,1,0};
        response->m_averageSpeed={0,0,0};
        response->addFrictionNew(node);
#if DEDICATED && !defined(_WIN32)
        CHECK(node->m_wheelSpin==0 && engine->m_dword1EC==0);
#else
        CHECK(std::isnan(node->m_wheelSpin) && std::isnan(engine->m_dword1EC));
#endif
    }
    node->m_wheelSpin=1;
    physics->setGravity(-9.82f);

    // Same event/template-manager setup as auto_use_ability_runtime.cpp.
    eventManager = new EventManager;
    objectTemplateManager = new ObjectTemplateManager;
    objectTemplateManager->setActiveObjectTemplate(defaults);
    mainConsoleObjects->registerConsoleObjects(consoleBindingList("world.objTemplVehicle"));
    // ELF generated executors 87958E0..879BF20: 19 dword fields and one bool byte;
    // slots 122/128 have no property. Values exercise every NewCar2 registration.
    struct Property { const char* name; float* field; const char* token; float value; };
    Property properties[] = {
        {"minRpm", &defaults->m_newCar2MinRpm, "1100", 1100},
        {"maxRpm", &defaults->m_newCar2MaxRpm, "5000", 5000},
        {"wheelInertia", &defaults->m_newCar2WheelInertia, "25", 25},
        {"engineFeedbackMod", &defaults->m_newCar2EngineFeedbackMod, "0.38", 0.38f},
        {"brakeTorque", &defaults->m_newCar2BrakeTorque, "2100", 2100},
        {"engineBrakeTorque", &defaults->m_newCar2EngineBrakeTorque, "750", 750},
        {"frictionTorque", &defaults->m_newCar2FrictionTorque, "101", 101},
        {"frictionMod", &defaults->m_newCar2FrictionMod, "1.5", 1.5f},
        {"slopeTorqueMod", &defaults->m_newCar2SlopeTorqueMod, "0.1", 0.1f},
        {"wheelLongFrictionMod", &defaults->m_newCar2WheelLongFrictionMod, "1.1", 1.1f},
        {"wheelLongDriveFrictionMod", &defaults->m_newCar2WheelLongDriveFrictionMod, "1.2", 1.2f},
        {"wheelLongPeakAt", &defaults->m_newCar2WheelLongPeakAt, "0.11", 0.11f},
        {"wheelLongMinDynamicFriction", &defaults->m_newCar2WheelLongMinDynamicFriction, "0.71", 0.71f},
        {"wheelLongScale", &defaults->m_newCar2WheelLongScale, "0.05", 0.05f},
        {"wheelLatFrictionMod", &defaults->m_newCar2WheelLatFrictionMod, "1.3", 1.3f},
        {"wheelLatDriveFrictionMod", &defaults->m_newCar2WheelLatDriveFrictionMod, "1.5", 1.5f},
        {"wheelLatPeakAt", &defaults->m_newCar2WheelLatPeakAt, "0.12", 0.12f},
        {"wheelLatMinDynamicFriction", &defaults->m_newCar2WheelLatMinDynamicFriction, "0.72", 0.72f},
        {"wheelLatScale", &defaults->m_newCar2WheelLatScale, "0.06", 0.06f},
    };
    for (const Property& property : properties)
    {
        const std::string name = std::string("newCar2.") + property.name;
        ConsoleObject* binding = mainConsoleObjects->getConsoleObject("ObjectTemplate", name.c_str());
        CHECK(binding && std::strcmp(binding->getArgType(0), "float") == 0);
        if (!binding) continue;
        std::string token = property.token;
        binding->execute(&token, 1);
        CHECK(*property.field == property.value);
    }
    ConsoleObject* clutch = mainConsoleObjects->getConsoleObject("ObjectTemplate", "newCar2.useClutchedTorque");
    CHECK(clutch && std::strcmp(clutch->getArgType(0), "bool") == 0);
    if (clutch) {
        std::string token = "1";
        clutch->execute(&token, 1);
        CHECK(defaults->m_newCar2UseClutchedTorque);
    }
    // BF2.exe 6826A0 / dedicated PE 62C780 / ELF 82A05D0, complete torque reader.
    // A unit distribution isolates the listed product order from curve interpolation:
    // PE (180 * .9) * .8 -> 4301999A; ELF 180 * float(.8 * .9) -> 43019999.
    defaults->m_engineType = 0xc2;
    defaults->m_torque = 180;
    for (float& sample : defaults->m_distributionA.m_samples) sample = 1;
    auto* car = new TickEngine(defaults);
    car->m_input = 0.5f;
    car->m_gear = 1;
    car->m_rotationInput = {0, 0, 0.8f};
    car->m_soundInput = 0.9f;
#if !DEDICATED || defined(_WIN32)
    CHECK(bits(bf2x87::store(bf2x87::engineRegister(car->getCurrentTorque()))) == 0x4301999au);
#else
    CHECK(bits(bf2x87::store(bf2x87::engineRegister(car->getCurrentTorque()))) == 0x43019999u);
#endif
    defaults->m_newCar2UseClutchedTorque = false;
    CHECK(bf2x87::store(bf2x87::engineRegister(car->getCurrentTorque())) == 144);
    car->m_gear = 0;
    CHECK(bf2x87::engineRegister(car->getCurrentTorque()) == 0);
    // ELF 82A5F94 / PEs 651EF4,60A3E6: unordered RPM selects sample 100.
    defaults->m_distributionA.m_samples[100]=0.7319f;
    defaults->m_distributionA.m_samples[101]=0.9137f;
    const auto lastTorque=bf2x87::mul(0.7319f,180.0f);
    CHECK(bf2x87::engineRegister(defaults->getTorque(std::numeric_limits<float>::quiet_NaN()))==lastTorque);
    defaults->m_distributionA.m_samples[37]=0.1234567f;
    defaults->m_distributionA.m_samples[38]=1.234567f;
    const auto frac=bf2x87::sub(bf2x87::mul(0.371f,100.0f),37.0f);
    const auto torqueReturn=bf2x87::mul(bf2x87::add(
        bf2x87::mul(bf2x87::sub(1.0f,frac),0.1234567f),bf2x87::mul(frac,1.234567f)),180.0f);
    CHECK(bf2x87::engineRegister(defaults->getTorque(0.371f))==torqueReturn); // retained return, not float(torqueReturn)
    car->m_input=0.371f; car->m_gear=1; car->m_rotationInput.z=0.819137f;
    CHECK(bf2x87::engineRegister(car->getCurrentTorque())==bf2x87::mul(torqueReturn,0.819137f));
    defaults->m_newCar2UseClutchedTorque=true; car->m_soundInput=0.731917f;
    const auto clutched=wheel_listing::pe
        ? bf2x87::mul(bf2x87::mul(torqueReturn,0.731917f),0.819137f)
        : bf2x87::mul(torqueReturn,bf2x87::store(bf2x87::mul(0.819137f,0.731917f)));
    CHECK(bf2x87::engineRegister(car->getCurrentTorque())==clutched);
    defaults->m_newCar2UseClutchedTorque=false;
    car->m_input=0.5f; car->m_gear=0; car->m_rotationInput.z=0.8f; car->m_soundInput=0.9f;
    defaults->m_numberOfGears=7;
    defaults->m_distributionB.m_samples[28]=0.9234f;
    defaults->m_distributionB.m_samples[29]=1.9123f;
    auto quotient=bf2x87::div(2.0f,7.0f);
#if !DEDICATED || defined(_WIN32)
    quotient=bf2x87::wide(bf2x87::store(quotient));
#endif
    const auto gearFraction=bf2x87::sub(bf2x87::mul(quotient,100.0f),28.0f);
    const auto ratioReturn=bf2x87::add(bf2x87::mul(bf2x87::sub(1.0f,gearFraction),0.9234f),
        bf2x87::mul(gearFraction,1.9123f));
    CHECK(bf2x87::engineRegister(defaults->getGearRatio(2))==ratioReturn); // ELF 82A5F47 / PE sampler 6090E0
    defaults->m_distributionB.m_samples[14]=0.7319f;
    defaults->m_distributionB.m_samples[15]=0.19317f;
    CHECK(bf2x87::engineRegister(car->getGearRatio(0))==bf2x87::mul(bf2x87::engineRegister(defaults->getGearRatio(1)),1.2f));
    defaults->m_numberOfGears=1;
    car->m_rotationInput.z = -0.8f;
    CHECK(bf2x87::store(bf2x87::engineRegister(car->getCurrentTorque())) == -144);
    car->m_gear = 1;
    CHECK(bf2x87::engineRegister(car->getCurrentTorque()) == 0);
    // BF2.exe 681D56..681E69 / dedicated PE 62BE85..62BF92 /
    // ELF 82A0068..82A0189 consume/reset RPM feedback, then map it through min/max.
    // Disable rotational limits and sound; this is the engine tick, not a game tick.
    defaults->m_newCar2MinRpm = 1000;
    defaults->m_newCar2MaxRpm = 5000;
    defaults->m_maxSpeed = {0, 0, 0};
    car->setParent(root);
    // Differential return: ELF 82A3994..82A3A45 / PE 629344..62941C.
    defaults->m_engineType=0xc6;
    rootNode->velocity={0.31917f,1.73191f,2.39173f};
    car->m_input=0.431917f; car->m_float1D4=0.231917f;
    auto fade=bf2x87::sub(1.0f,bf2x87::div(bf2x87::squareRoot(wheel_listing::dot(
        wheel_listing::load(rootNode->velocity),wheel_listing::load(rootNode->velocity),wheel_listing::xyz)),20.0f));
    if (wheel_listing::pe) fade=bf2x87::wide(bf2x87::store(fade));
    const float turn=bf2x87::store(bf2x87::mul(fade,1.5f));
    CHECK(bf2x87::engineRegister(car->getCurrentDifferentialRPM(1))==bf2x87::mul(
        bf2x87::sub(1.0f,bf2x87::mul(turn,car->m_float1D4)),car->m_input));
    CHECK(bf2x87::engineRegister(car->getCurrentDifferentialRPM(-1))==bf2x87::mul(
        bf2x87::add(bf2x87::mul(turn,car->m_float1D4),1.0f),car->m_input));
    CHECK(bf2x87::engineRegister(car->getCurrentDifferentialRPM(0))==bf2x87::wide(car->m_input));
    CHECK(bf2x87::engineRegister(car->getCurrentDifferentialRPM(std::numeric_limits<float>::quiet_NaN()))==bf2x87::wide(car->m_input));
    rootNode->velocity={std::numeric_limits<float>::quiet_NaN(),0,0};
#if !DEDICATED || defined(_WIN32)
    CHECK(bf2x87::engineRegister(car->getCurrentDifferentialRPM(1))==bf2x87::wide(car->m_input));
#else
    CHECK(std::isnan(bf2x87::store(bf2x87::engineRegister(car->getCurrentDifferentialRPM(1)))));
#endif
    rootNode->velocity={0,0,0}; defaults->m_engineType=0xc2;
    car->m_engineRunning = true;
    car->m_input = 0.2f;
    car->m_rotationInput.z = 0.8f;
    car->m_soundInput = 1;
    car->m_dword1EC = 6000;
    car->m_dword1F0 = 2;
    const float spinBeforeTick = node->m_wheelSpin;
    car->handleUpdate(1.0f / 30.0f, 4);
    CHECK(car->m_input == 0.5f);
    CHECK(car->m_dword1EC == 0 && car->m_dword1F0 == 0);
    CHECK(car->m_rotationInput.z == 0.8f);
    CHECK(car->m_gear == 1 && car->m_soundInput == 1 && !car->m_byte1DC);
    CHECK(node->m_wheelSpin == spinBeforeTick);
    car->m_input=std::numeric_limits<float>::quiet_NaN(); car->m_soundInput=0.5f;
    car->handleUpdate(0,4);
    CHECK(car->m_input==1.2f); // PE 62C06C / ELF 829F7F0: unordered upper clamp
    // PE 62C0B1..62C0D5 / ELF 829F848..829F862 retains heated across its float store.
    defaults->m_heatIncrement=0.317913f; defaults->m_coolingFactor=0.091737f;
    for (int i=0; i!=64; ++i) {
        car->m_input=0.31917f+i*0.001173f; car->m_soundInput=0.371917f; car->m_heat=0.219173f;
        const float damped=bf2x87::store(bf2x87::mul(car->m_input,0.99f));
        auto next=bf2x87::add(0.0f,bf2x87::mul(damped,bf2x87::sub(1.0f,car->m_soundInput)));
        if (!wheel_listing::pe) next=bf2x87::wide(bf2x87::store(next));
        const float expected=bf2x87::store(bf2x87::sub(bf2x87::add(
            bf2x87::mul(defaults->m_heatIncrement,next),car->m_heat),defaults->m_coolingFactor));
        car->handleUpdate(0,4);
        CHECK(bits(car->m_heat)==bits(expected));
    }
    defaults->m_heatIncrement=-1; defaults->m_coolingFactor=0;
    // Classic integration in handleUpdate: PE 62BAF0 / ELF 829F620.
    defaults->m_engineType=0x42; defaults->m_numberOfGears=5;
    car->observeCalls=true;
    for (int i=0; i!=32; ++i) {
        defaults->m_torque=180.7319f+i*0.017391f;
        car->m_input=0.319173f; car->m_rotationInput.z=0.2f; car->m_soundInput=0.731917f;
        const float averageRpm=137.1917f+i*1.173f;
        car->m_gear=3; car->m_dword1EC=averageRpm; car->m_dword1F0=1;
        float numerator;
        if (wheel_listing::pe) numerator=bf2x87::store(bf2x87::mul(bf2x87::mul(
            bf2x87::mul(defaults->m_torque,1.5f),1.5f),0.05f));
        else {
            numerator=bf2x87::store(bf2x87::mul(defaults->m_torque,0.05f));
            numerator=bf2x87::store(bf2x87::mul(1.5f,numerator));
            numerator=bf2x87::store(bf2x87::mul(1.5f,numerator));
        }
        const auto quotient=bf2x87::div(numerator,16.0f);
        const auto factor=wheel_listing::pe?bf2x87::mul(quotient,0.0016666667f):bf2x87::div(quotient,600.0f);
        const float nextRotation=0.2f*0.731917f;
        const float damped=bf2x87::store(bf2x87::mul(0.319173f,0.99f));
        const float expected=bf2x87::store(bf2x87::add(damped,bf2x87::mul(
            bf2x87::sub(nextRotation,averageRpm),factor)));
        car->calls.clear(); car->handleUpdate(0,4);
        CHECK(bits(car->m_input)==bits(expected) &&
            car->calls.substr(0,5)==(wheel_listing::pe?"33t11":"t3311"));
    }
    car->observeCalls=false;
    defaults->m_engineType=0xc2; defaults->m_numberOfGears=1; defaults->m_torque=180;
    car->m_gear=1; car->m_rotationInput.z=0.8f;
    // PE 62C174 / ELF 829FFA9: the clutch step survives the add until its store.
    defaults->m_gearChangeTime=0.719137f;
    for (int i=0; i!=32; ++i) {
        const float dt=0.00071391f*(i+1), before=0.731917f;
        car->m_input=0.2f; car->m_soundInput=before; car->m_gearChange=0; car->m_byte1DC=false;
        const auto half=bf2x87::div(dt,defaults->m_gearChangeTime);
        const auto step=wheel_listing::pe ? bf2x87::add(half,half)
            : bf2x87::div(bf2x87::add(dt,dt),defaults->m_gearChangeTime);
        const float expected=bf2x87::store(bf2x87::add(before,step));
        car->handleUpdate(dt,4);
        CHECK(bits(car->m_soundInput)==bits(expected));
    }
    // PE 62BAA0 / ELF 82A0670: one ratio return is spilled before the other call.
    defaults->m_numberOfGears=7;
    for (int i=0; i!=102; ++i) defaults->m_distributionB.m_samples[i]=(i+1)*0.019173f;
    car->m_gear=2;
    const auto current=bf2x87::engineRegister(car->getGearRatio(2)), target=bf2x87::engineRegister(car->getGearRatio(3));
    const float expectedRatio=bf2x87::store(wheel_listing::pe
        ? bf2x87::div(target,bf2x87::store(current))
        : bf2x87::div(bf2x87::store(target),current));
    car->observeCalls=true; car->calls.clear(); car->setGearChange(1);
    CHECK(bits(car->m_gearChangeRatio)==bits(expectedRatio) &&
        car->calls==(wheel_listing::pe?"23":"32"));
    car->observeCalls=false;
    defaults->m_numberOfGears=1; car->m_gear=1; car->m_gearChange=0;
    // Spring projection: BF2.exe 6E6D48 / PE 69AFA8 / ELF 836671B.
    auto* positionObserver=new SpringPosition(data,wheel);
    for (const auto& q : wheel_goldens::travel) if (q.precision==goldenPrecision) {
        positionObserver->position={0,0,0}; response->m_contactCount=1;
        response->m_averageNormal=goldenVector(q.input);
        response->m_positionalAdjusts=goldenVector(q.input+3);
        response->m_rootPositionalAdjusts=goldenVector(q.input+6);
        response->solveImpulse(positionObserver);
        const Vec3 actual=positionObserver->getAbsolutePosition();
        CHECK(goldenScalar(actual.x,q.output[0]));
        CHECK(goldenScalar(actual.y,q.output[1]));
        CHECK(goldenScalar(actual.z,q.output[2]));
    }
    for (int i=0; i!=32; ++i) {
        const Vec3 n={0.173917f,0.819137f,0.391731f};
        const auto nn=wheel_listing::dot(wheel_listing::load(n),wheel_listing::load(n),wheel_listing::yxz);
        const auto inverse=bf2x87::div(1.0f,bf2x87::squareRoot(wheel_listing::pe
            ? bf2x87::wide(bf2x87::store(nn)):nn));
        const Vec3 u=wheel_listing::spill({bf2x87::mul(n.x,inverse),bf2x87::mul(n.y,inverse),bf2x87::mul(n.z,inverse)});
        const Vec3 pa={0.719137f+i*0.017391f,0.391731f,-0.173917f};
        const Vec3 ra={0.19317f,0.27139f,-0.0817f};
        const auto p=wheel_listing::dot(wheel_listing::load(pa),wheel_listing::load(u),
            wheel_listing::pe?wheel_listing::yzx:wheel_listing::yxz);
        const auto r=wheel_listing::dot(wheel_listing::load(ra),wheel_listing::load(u),
            wheel_listing::pe?wheel_listing::yzx:wheel_listing::xyz);
        const auto travel=bf2x87::sub(p,r);
        const Vec3 correction=wheel_listing::spill({bf2x87::mul(u.x,travel),bf2x87::mul(u.y,travel),bf2x87::mul(u.z,travel)});
        positionObserver->position={0,0,0};
        response->m_contactCount=1; response->m_averageNormal=n;
        response->m_positionalAdjusts=pa; response->m_rootPositionalAdjusts=ra;
        response->solveImpulse(positionObserver);
        const Vec3 after=positionObserver->getAbsolutePosition();
        CHECK(bits(after.x)==bits(correction.x));
        CHECK(bits(after.y)==bits(correction.y));
        CHECK(bits(after.z)==bits(correction.z));
    }
    response->m_contactCount=1;
    response->m_averageNormal={std::numeric_limits<float>::quiet_NaN(),0.7f,0.2f};
    response->solveImpulse(positionObserver);
    CHECK(std::isnan(response->m_averageNormal.y) && std::isnan(response->m_averageNormal.z));
    // The hull arm runs the same production solveImpulse with typed observers;
    // only isServer, position stores and emitted impulses are modeled here.
    auto* logic=new ServerFlagObserver;
    gameLogic=logic;
    auto* hullData=new SimpleObjectTemplate;
    auto* hull=new Root(hullData);
    auto* hullNode=new HullNode;
    hullNode->m_object=hull; hull->m_physicsNode=hullNode;
    auto* hullResponse=new ResponsePhysics;
    hullResponse->setObject(hull);
    for (int i=0; i!=32; ++i) {
        float weights[]={1.3917f+i*0.017391f,0.731917f};
        Vec3 velocities[]={{0.39173f,1.81739f,-0.71913f},{1.3917f,-0.31917f,0.81913f}};
        if (i>=16) for (int c=0; c!=2; ++c) {
            weights[c]*=8192;
            velocities[c].x*=8192; velocities[c].y*=8192; velocities[c].z*=8192;
        }
        const Vec3 normals[]={{0.19317f,0.81739f,0.37191f},{0.31917f,0.73191f,0.51917f}};
        auto sum=bf2x87::wide(0.0f);
        for (float w:weights) {
            sum=bf2x87::add(w,sum);
            if (!wheel_listing::pe) sum=bf2x87::wide(bf2x87::store(sum));
        }
        auto inverse=bf2x87::div(1.0f,sum);
        const float storedInverse=bf2x87::store(inverse);
        if (!wheel_listing::pe) inverse=bf2x87::wide(storedInverse);
        hullResponse->m_contacts.clear();
        for (int c=0; c!=2; ++c) {
            ResponsePhysics::Contact contact;
            contact.position={0,0,0}; contact.negativeSpeed=velocities[c];
            contact.normal=normals[c]; contact.normalSpeed=weights[c];
            contact.friction=0.719137f; contact.elasticity=0.319173f;
            hullResponse->m_contacts.push_back(contact);
        }
        hullNode->impulses.clear();
        hullResponse->m_contactCount=2; hullResponse->m_pushLevel=3;
        hullResponse->m_peakAdjustSq=0;
        hullResponse->m_positionalAdjusts={0.2317f,0.7193f,0.3917f};
        hullResponse->solveImpulse(hullNode);
        CHECK(hullNode->impulses.size()==2);
        for (int c=0; c!=2; ++c) {
            const Vec3 expected=wheel_listing::contact(velocities[c],normals[c],weights[c],
                0.719137f,0.319173f,inverse);
            const Vec3 actual=hullNode->impulses[c];
            CHECK(bits(actual.x)==bits(expected.x) && bits(actual.y)==bits(expected.y) && bits(actual.z)==bits(expected.z));
            inverse=bf2x87::wide(storedInverse);
        }
        const auto squared=wheel_listing::dot(wheel_listing::load({0.2317f,0.7193f,0.3917f}),
            wheel_listing::load({0.2317f,0.7193f,0.3917f}),wheel_listing::pe?wheel_listing::yxz:wheel_listing::xyz);
        CHECK(bits(hullResponse->m_hardPush)==bits(bf2x87::store(bf2x87::mul(
            bf2x87::sub(bf2x87::squareRoot(squared),0.5f),100.0f))));
    }
    for (const auto& q : wheel_goldens::contact) if (q.precision==goldenPrecision) {
        hullResponse->m_contacts.clear();
        for (int c=0; c!=2; ++c) {
            ResponsePhysics::Contact value;
            value.position={0,0,0}; value.negativeSpeed=goldenVector(q.input);
            value.normal=goldenVector(q.input+3); value.normalSpeed=fromBits(q.input[6+c]);
            value.friction=fromBits(q.input[8]); value.elasticity=fromBits(q.input[9]);
            hullResponse->m_contacts.push_back(value);
        }
        hullNode->impulses.clear(); hullResponse->m_contactCount=2;
        hullResponse->m_positionalAdjusts={.1f,.2f,.3f};
        hullResponse->solveImpulse(hullNode);
        CHECK(hullNode->impulses.size()==2 && goldenMatch(hullNode->impulses[0],q.output));
    }
    // Unordered contact weight poisons the PE sum, while ELF selects zero for
    // that weight. Its own impulse is still NaN; the following contact distinguishes them.
    for (int c=0; c!=2; ++c) {
        ResponsePhysics::Contact contact;
        contact.position={0,0,0}; contact.negativeSpeed={0.3f,1.2f,0.7f};
        contact.normal={0.1f,0.9f,0.3f}; contact.friction=0.3f; contact.elasticity=0.1f;
        contact.normalSpeed=c?1.0f:std::numeric_limits<float>::quiet_NaN();
        hullResponse->m_contacts.push_back(contact);
    }
    hullResponse->m_contactCount=2; hullResponse->m_positionalAdjusts={0.1f,0.1f,0.1f};
    hullNode->impulses.clear(); hullResponse->solveImpulse(hullNode);
    CHECK(hullNode->impulses.size()==2);
#if !DEDICATED || defined(_WIN32)
    CHECK(std::isnan(hullNode->impulses[1].x));
#else
    CHECK(std::isfinite(hullNode->impulses[1].x));
#endif
    hullResponse->m_pushLevel=4; hullResponse->m_peakAdjustSq=0;
    hullResponse->m_positionalAdjusts={std::numeric_limits<float>::quiet_NaN(),0.1f,0.2f};
    hullResponse->solveImpulse(hullNode);
#if !DEDICATED || defined(_WIN32)
    CHECK(hullResponse->m_hardPush==-50 && hullResponse->m_peakAdjustSq==0);
#else
    CHECK(std::isnan(hullResponse->m_hardPush) && std::isnan(hullResponse->m_peakAdjustSq));
#endif
    hullResponse->m_pushLevel=std::numeric_limits<int>::min();
    hullResponse->solveImpulse(hullNode);
    CHECK(hullResponse->m_pushLevel==3); // image decrement wraps before clamping
    auto* materials=new ContactMaterials;
    materialManager=materials;
    // solveImpulse's effect tail: only a typed null-sound observer receives playAt.
    // PE spills z*.05 before adding position; ELF retains all three products.
    for (int i=0; i!=64; ++i) {
        const Vec3 normal={sample(-1,1),sample(-1,1),sample(-1,1)};
        const Vec3 position={sample(-1,1),sample(-1,1),sample(-1,1)};
        hullResponse->m_effect1.id0=2; hullResponse->m_effect1.id1=3;
        hullResponse->m_effect1.active=1;
        hullResponse->m_effect1.normal=normal; hullResponse->m_effect1.position=position;
        hullResponse->solveImpulse(hullNode);
        const Vec3 wanted={bf2x87::store(bf2x87::add(bf2x87::mul(normal.x,0.05f),position.x)),
            bf2x87::store(bf2x87::add(bf2x87::mul(normal.y,0.05f),position.y)),
            bf2x87::store(bf2x87::add(wheel_listing::pe?wheel_listing::f32(bf2x87::mul(normal.z,0.05f))
                :bf2x87::mul(normal.z,0.05f),position.z))};
        const Vec3 actual=materials->sound.at;
        CHECK(bits(actual.x)==bits(wanted.x) && bits(actual.y)==bits(wanted.y) && bits(actual.z)==bits(wanted.z));
        CHECK(materials->sound.flags==1 && materials->sound.calls==unsigned(i+1) && hullResponse->m_effect1.active==2);
    }
    // Remaining tick consumers, with no render/light manager or sound update.
    auto* lightData=new LightSourceTemplate;
    lightData->setAffectingType(2);
    auto* light=new LightSource(lightData);
    car->m_lightSource=light;
    car->m_byte208=true; car->m_dword204=0x3f800000; car->m_soundInput=1;
    for (int i=0; i!=64; ++i) {
        car->m_soundRpm=sample(0,0.9f);
        const float wanted=bf2x87::store(bf2x87::add(bf2x87::mul(car->m_soundRpm,0.9f),0.1f));
        car->handleUpdate(0,4);
        CHECK(bits(light->getAttenuationIntensity())==bits(wanted));
    }
    car->m_lightSource=nullptr;
    defaults->m_numberOfGears=2;
    root->setAbsoluteTransformation(Mat4::getIdentity());
    Mat4 carTransform=Mat4::getIdentity();
    // BF2.exe 68218F..6821A1 / PE 429880: (z+y)+x cancels to zero;
    // ELF 829FEDF..829FEF4: (y+x)+z retains the positive final component.
    carTransform.m[8]=carTransform.m[9]=carTransform.m[10]=1;
    car->observeFrame=true; car->frame=carTransform;
    car->observeCalls=true; car->calls.clear();
    rootNode->velocity={std::ldexp(1.0f,100),-std::ldexp(1.0f,100),1};
    car->m_gear=1; car->m_gearChange=0; car->m_input=0.9f; car->m_soundInput=1;
    car->handleUpdate(0,4);
    CHECK(car->m_gearChange==(wheel_listing::pe?1:0) &&
        car->calls==(wheel_listing::pe?"12":""));
    carTransform.m[8]=0.3f; carTransform.m[9]=0.8f; carTransform.m[10]=0.4f;
    car->frame=carTransform;
    for (int i=0; i!=129; ++i) {
        const Mat4& t=car->getAbsoluteTransformation();
        const Vec3 forward={t.m[8],t.m[9],t.m[10]};
        const float vx=sample(-10000,10000), vy=-(vx*forward.x)/forward.y;
        rootNode->velocity={vx,vy,sample(-0.001f,0.001f)};
        if (i==128) rootNode->velocity.x=std::numeric_limits<float>::quiet_NaN();
        const auto dot=wheel_listing::dot(wheel_listing::load(rootNode->velocity),wheel_listing::load(forward),
            wheel_listing::pe?wheel_listing::zyx:wheel_listing::yxz);
        // ELF 829FEF8 FUCOMPI / JB skips unordered, matching BF2.exe/PE.
        const bool shift=forward.y<0.174f || dot<=bf2x87::wide(0.0f);
        car->m_gear=1; car->m_gearChange=0; car->m_input=0.9f; car->m_soundInput=1;
        car->calls.clear(); car->handleUpdate(0,4);
        CHECK(car->m_gearChange==(shift?1:0) &&
            car->calls==(shift?(wheel_listing::pe?"12":"21"):""));
        if (i==128) CHECK(car->m_gearChange==0 && car->calls.empty());
    }
    car->observeCalls=false;
    defaults->m_numberOfGears=1;
    auto* sprint=new SprintObserver;
    auto* heights=new HeightObserver;
    auto* bounds=new BoundsObserver;
    bounds->bounds.m_min={-1,std::ldexp(1.0f,-26),-1}; bounds->bounds.m_max={1,1,1};
    root->m_collisionMesh=bounds;
    root->sprint=sprint; heightmapCluster=heights;
    root->setAbsolutePosition({0,2,0}); rootNode->velocity={0,0,0};
    defaults->m_dampenSprintRotationalForceInAirMod=0.31917f;
    for (int i=0; i!=65; ++i) {
        defaults->m_sprintGear1Dampen=0.71917f+i*0.00317f;
        car->m_gear=1; car->m_gearChange=0; car->m_input=0.01917f+i*0.000917f; car->m_soundInput=1;
        if (i==64) car->m_input=std::numeric_limits<float>::quiet_NaN();
        const Mat4& t=car->getAbsoluteTransformation();
        const Vec3 forward={t.m[8],t.m[9],t.m[10]};
        auto scale=bf2x87::div(12.0f,defaults->m_sprintGear1Dampen);
        if (wheel_listing::pe) scale=wheel_listing::f32(scale);
        Vec3 wanted=wheel_listing::spill({bf2x87::mul(forward.x,scale),bf2x87::mul(forward.y,scale),bf2x87::mul(forward.z,scale)});
        wanted=wheel_listing::spill({bf2x87::mul(wanted.x,sprint->sprintFactor),bf2x87::mul(wanted.y,sprint->sprintFactor),bf2x87::mul(wanted.z,sprint->sprintFactor)});
        float input=car->m_input;
        if (wheel_listing::pe && std::isnan(input)) input=0;
        if (input<0) input=0; if (input>1) input=1;
        auto factor=bf2x87::sub(1.0f,input);
        if (wheel_listing::pe) factor=wheel_listing::f32(factor);
        wanted=wheel_listing::spill({bf2x87::mul(wanted.x,factor),bf2x87::mul(wanted.y,factor),bf2x87::mul(wanted.z,factor)});
        const bool airborne=bf2x87::sub(bf2x87::add(bounds->bounds.m_min.y,root->getAbsolutePosition().y),1.0f)>bf2x87::wide(heights->terrain);
        const float modifier=airborne?defaults->m_dampenSprintRotationalForceInAirMod:1.0f;
        const Vec3 rotational=wheel_listing::spill({bf2x87::mul(wanted.x,modifier),bf2x87::mul(wanted.y,modifier),bf2x87::mul(wanted.z,modifier)});
        car->handleUpdate(0,4);
        const auto same=[](float a,float b) { return std::isnan(b)?std::isnan(a):bits(a)==bits(b); };
        CHECK(same(rootNode->sprintLinear.x,wanted.x) && same(rootNode->sprintLinear.y,wanted.y) && same(rootNode->sprintLinear.z,wanted.z));
        CHECK(same(rootNode->sprintRotational.x,rotational.x) && same(rootNode->sprintRotational.y,rotational.y) && same(rootNode->sprintRotational.z,rotational.z));
    }
    // Fixed tick stores: clutch FADD consumes the live FDIV, light FMUL stays
    // live through FADD, and sprint uses the image's spill and bounds decisions.
    car->m_lightSource=light;
    for (const auto& q : wheel_goldens::tick) if (q.precision==goldenPrecision) {
        defaults->m_gearChangeTime=fromBits(q.input[1]);
        defaults->m_sprintGear1Dampen=fromBits(q.input[4]);
        car->m_soundInput=fromBits(q.input[2]); car->m_soundRpm=fromBits(q.input[3]);
        car->m_input=fromBits(q.input[5]); car->m_gear=1; car->m_gearChange=0; car->m_byte1DC=false;
        car->frame=Mat4::getIdentity();
        car->frame.m[8]=fromBits(q.input[6]); car->frame.m[9]=fromBits(q.input[7]); car->frame.m[10]=fromBits(q.input[8]);
        car->handleUpdate(fromBits(q.input[0]),4);
        CHECK(goldenScalar(car->m_soundInput,q.output[0]));
        CHECK(goldenScalar(light->getAttenuationIntensity(),q.output[1]));
        CHECK(goldenScalar(rootNode->sprintLinear.x,q.output[2]));
        CHECK(goldenScalar(rootNode->sprintLinear.y,q.output[3]));
        CHECK(goldenScalar(rootNode->sprintLinear.z,q.output[4]));
        CHECK(goldenScalar(rootNode->sprintRotational.x,q.output[5]));
        CHECK(goldenScalar(rootNode->sprintRotational.y,q.output[6]));
        CHECK(goldenScalar(rootNode->sprintRotational.z,q.output[7]));
    }
    car->m_lightSource=nullptr;
    // getCurrentRatio and feedbackLoop: fixed outputs from the exact instruction emulator.
    auto* generic=new Engine(defaults);
    generic->setParent(root); generic->updateFlags(0,0x8000u);
    generic->setRelativeTransformation(Mat4::getIdentity());
    root->sprint=nullptr; rootNode->velocity={0,0,0}; root->updateFlags(0,1u);
    Mat4 propulsionFrame=Mat4::getIdentity();
    propulsionFrame.m[8]=.31917f; propulsionFrame.m[9]=.731917f; propulsionFrame.m[10]=-.51917f;
    propulsionFrame.m[13]=2; root->setAbsoluteTransformation(propulsionFrame);
    defaults->m_engineType=4; defaults->m_numberOfGears=7;
    defaults->m_torque=180; defaults->m_distributionA.m_samples[100]=0.7319f;
    generic->m_gear=2; generic->m_input=1;
    for (const auto& q : wheel_goldens::engine) if (q.precision==goldenPrecision) {
        defaults->m_distributionB.m_samples[28]=fromBits(q.input[0]);
        defaults->m_distributionB.m_samples[29]=fromBits(q.input[1]);
        defaults->m_differential=fromBits(q.input[2]);
        const float scale=fromBits(q.input[3]);
        const auto ratio=bf2x87::engineRegister(generic->getCurrentRatio());
        CHECK(bits(bf2x87::store(bf2x87::mul(ratio,scale)))==q.output[0]);
        generic->m_float1C8=-100;
        generic->feedbackLoop({0,0,scale},{0,0,1});
        CHECK(bits(generic->m_float1C8)==q.output[1]);
        defaults->m_engineType=0; generic->m_float1D0=0.371f; generic->m_float1C8=0.7319f;
        generic->feedbackLoop({0,0,scale},{0,0,1});
        CHECK(bits(generic->m_float1C8)==q.output[2]);
        defaults->m_engineType=1; generic->m_input=1;
        generic->updatePhysics(0);
        CHECK(goldenMatch(rootNode->propulsion,q.output+3));
        defaults->m_engineType=4;
    }
    // PE 62AC06 / ELF 82A1521: z+y+x versus y+x+z, independently of return widths.
    auto* order=new FeedbackEngine(defaults);
    order->m_input=1; order->m_float1C8=-100;
    order->feedbackLoop({std::ldexp(1.0f,100),-std::ldexp(1.0f,100),1},{1,1,1});
    CHECK(order->m_float1C8==(wheel_listing::pe?0.0f:1.0f));
    // PE 62ACB4 / ELF 82A15D5: unordered input selects the nonnegative arm.
    order->m_input=std::numeric_limits<float>::quiet_NaN(); order->m_float1C8=0;
    order->feedbackLoop({0,0,1},{0,0,1}); CHECK(order->m_float1C8==1);
    order->m_input=1; order->m_float1C8=.25f;
    order->feedbackLoop({0,0,std::numeric_limits<float>::quiet_NaN()},{0,0,1});
    CHECK(order->m_float1C8==.25f); // unordered load never replaces the accumulator
    defaults->m_engineType=0; order->m_float1D0=std::numeric_limits<float>::quiet_NaN();
    order->m_float1C8=.5f; order->feedbackLoop({0,0,1},{0,0,1});
    CHECK(bits(order->m_float1C8)==0x3efd70a4u && std::isnan(order->m_float1D0));
    defaults->m_engineType=0x20; order->m_float1D0=0;
    order->feedbackLoop({0,0,std::numeric_limits<float>::quiet_NaN()},{0,0,1});
    CHECK(wheel_listing::pe?order->m_float1C8==-1.25f:std::isnan(order->m_float1C8));
    // Tracked drive, ELF 836D6B2..836D7BF / dedicated PE 69A31D..69A39D.
    auto* tracked=new TrackedEngine(defaults);
    tracked->setParent(root); tracked->m_gear=2; tracked->m_byte1DC=false;
    defaults->m_engineType=6; wheel->engine=tracked;
    rootNode->velocity={0,0,0}; physics->setGravity(0);
    root->setAbsoluteTransformation(Mat4::getIdentity());
    wheel->setRelativeTransformation(Mat4::getIdentity()); wheel->setRelativePosition({1,0,0});
    response->setPermanentGrip(8); response->m_averageResistance=0;
    for (const auto& q : wheel_goldens::tracked) if (q.precision==goldenPrecision) {
        defaults->m_distributionB.m_samples[28]=fromBits(q.input[0]);
        defaults->m_distributionB.m_samples[29]=fromBits(q.input[1]);
        defaults->m_differential=fromBits(q.input[2]);
        tracked->m_float1D4=fromBits(q.input[3]); tracked->m_input=fromBits(q.input[4]);
        tracked->m_soundInput=fromBits(q.input[5]);
        response->m_grip=8; response->m_contactCount=1; response->m_averageNormal={0,1,0};
        response->m_averageSpeed={0,0,0}; response->m_averageFriction=1;
        response->addFriction(node);
        if (bits(node->m_wheelSpin)!=q.output[0]) std::fprintf(stderr,
            "tracked spin actual %08x expected %08x side %g\n",bits(node->m_wheelSpin),q.output[0],node->getRelativePosition().x);
        CHECK(bits(node->m_wheelSpin)==q.output[0]);
    }
    // Getter goldens encode every retained bit as significand*2^exponent.
    // Reconstructing an integer and scaling by an exact power of two introduces
    // no rounding. No production sampling or torque formula supplies the expected value.
    rootNode->velocity={0,0,0}; defaults->m_numberOfGears=7;
    for (const auto& q : wheel_goldens::getters) if (q.precision==goldenPrecision) {
        const float a=fromBits(q.input[0]), b=fromBits(q.input[1]);
        defaults->m_engineType=0xc2; defaults->m_torque=180;
        defaults->m_newCar2UseClutchedTorque=true;
        defaults->m_distributionA.m_samples[37]=a; defaults->m_distributionA.m_samples[38]=b;
        defaults->m_distributionB.m_samples[28]=a; defaults->m_distributionB.m_samples[29]=b;
        defaults->m_distributionB.m_samples[14]=a; defaults->m_distributionB.m_samples[15]=b;
        car->m_input=.371f; car->m_gear=1;
        car->m_rotationInput.z=fromBits(q.input[2]); car->m_soundInput=fromBits(q.input[3]);
        bf2x87::Real actual;
        switch (q.mode) {
        case 0: actual=bf2x87::engineRegister(defaults->getTorque(.371f)); break;
        case 1: actual=bf2x87::engineRegister(car->getCurrentTorque()); break;
        case 2: actual=bf2x87::engineRegister(defaults->getGearRatio(2)); break;
        case 3: actual=bf2x87::engineRegister(car->getGearRatio(0)); break;
        default:
            defaults->m_engineType=0xc6; car->m_float1D4=a; car->m_input=b;
            actual=bf2x87::engineRegister(car->getCurrentDifferentialRPM(1)); break;
        }
        const auto expected=bf2x87::mul(bf2x87::wide(q.significand),std::ldexp(1.0f,q.exponent));
        CHECK(actual==expected);
    }
    std::printf("wheel contact: %d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
