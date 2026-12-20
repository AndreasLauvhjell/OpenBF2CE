// [TEMP] [CHOSEN, not recovered] Real constructors and sampler bodies; only
// service publication and private-field access are test scaffolding.
#include "sampler_fixture.h"
#include "effect_bundle_fixture.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/Weapons/FireComponents/FireComp.h"
#include "../../BF2/Game/Objects/Weapons/FireComponents/SingleFireComp.h"
#include "../../BF2/Game/Objects/SingleFireCompTemplate.h"
#include "../../BF2/Game/Objects/Weapons/GenericFireArm.h"
#include "../../BF2/Game/Objects/GenericFireArmTemplate.h"
#include "../../BF2/Game/Objects/Projectiles/GenericProjectile.h"
#include "../../BF2/Game/Objects/Projectiles/GenericProjectileTemplate.h"
#include "../../BF2/Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.h"
#include "../../BF2/Game/Objects/Fx/Particle.h"
#include "../../BF2/Game/Objects/Fx/ParticleTemplate.h"
#include "../../BF2/Physics/Material.h"
#include "../../BF2/Physics/MaterialManager.h"
#include "../../BF2/Physics/PointPhysicsNode.h"
#include "../../BF2/Physics/PhysicsNodeManager.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../BF2/Core/EventManager.h"
#include "../../BF2/Animation/BoneAnimation/AnimationSystem.h"
#include "../../BF2/Core/Ids.h"
#include "../../BF2/Game/IGame.h"
namespace dice { namespace hfe { namespace world {
extern ResponsePhysicsManager* responsePhysicsManager;
extern PhysicsNodeManager* physicsNodeManager;
extern IBase* materialManager;
} } }
namespace retail_seam {
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace anim = dice::anim;
namespace {
// Explicit instantiation's access exemption exposes member pointers without
// changing production headers, layouts, virtual dispatch, or compiler options.
template<class Tag, typename Tag::Type Member> struct MemberAccess
{ friend typename Tag::Type member(Tag) { return Member; } };
#define REPLAY_MEMBER(Tag, TypeName, MemberType, Name) \
    struct Tag { using Type = MemberType TypeName::*; friend Type member(Tag); }; \
    template struct MemberAccess<Tag, &TypeName::Name>;
REPLAY_MEMBER(OwnerSeed, GenericFireArm, int, m_dword1C4)
REPLAY_MEMBER(LaunchTime, GenericProjectile, float, m_worldLaunchTime)
REPLAY_MEMBER(ParticleTTL, Particle, float, m_timeToLive)
REPLAY_MEMBER(RecoilPitch, SoldierBasedRecoilComp, float, m_pitchRecoil)
REPLAY_MEMBER(RecoilYaw, SoldierBasedRecoilComp, float, m_yawRecoil)
REPLAY_MEMBER(RecoilZoom, SoldierBasedRecoilComp, bool, m_zoomed)
#undef REPLAY_MEMBER
struct RecoilCalculate { using Type = void (SoldierBasedRecoilComp::*)(); friend Type member(RecoilCalculate); };
template struct MemberAccess<RecoilCalculate, &SoldierBasedRecoilComp::calcRecoil>;
struct ReplayFire : SingleFireComp
{
    explicit ReplayFire(SingleFireCompTemplate* value) : SingleFireComp(value) {}
    unsigned int randomState() const { return m_random.m_seed; }
};
struct ReplayWeapon : GenericFireArm
{
    explicit ReplayWeapon(GenericFireArmTemplate* value) : GenericFireArm(value) {}
    IPlayer* answer=nullptr;
    bool hasAnswer=false;
    IPlayer* getPlayer() override { return hasAnswer ? answer : GenericFireArm::getPlayer(); }
};
struct ReplayProjectile : GenericProjectile
{
    explicit ReplayProjectile(GenericProjectileTemplate* value) : GenericProjectile(value) {}
    const Vec3& (*positionAnswer)(void*)=nullptr;
    int (*materialAnswer)(void*)=nullptr;
    void* context=nullptr;
    const Vec3& getAbsolutePosition() const override
    { return positionAnswer ? positionAnswer(context) : GenericProjectile::getAbsolutePosition(); }
    int getMaterial() const override
    { return materialAnswer ? materialAnswer(context) : GenericProjectile::getMaterial(); }
};
// A real empty bundle supplies the existing real ObjectManager/culler fixture.
// It receives no updates; it merely keeps that environment alive for the object.
struct Environment
{
    EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor{&anchorTemplate};
};
struct FireEnvironment
{
    EventManager* previousEvents = eventManager;
    anim::AnimationSystemTemplateManager* previousAnimations = anim::animationSystemTemplateManager;
    EventManager events;
    anim::AnimationSystemTemplateManager* animations;
    FireEnvironment()
    {
        eventManager = &events;
        animations = new anim::AnimationSystemTemplateManager;
        anim::animationSystemTemplateManager = animations;
    }
    ~FireEnvironment()
    {
        delete animations;
        anim::animationSystemTemplateManager = previousAnimations;
        eventManager = previousEvents;
    }
};
struct ReplayPointNode : PointPhysicsNode
{
    unsigned int speedWrites = 0;
    Vec3 speedArgument{0,0,0};
    unsigned int rotationWrites = 0;
    Vec3 rotationArgument{0,0,0};
    void setPositionalSpeed(const Vec3& value) override
    {
        speedArgument = value;
        ++speedWrites;
        PointPhysicsNode::setPositionalSpeed(value);
    }
    void setRotationalSpeed(const Vec3& value) override
    {
        rotationArgument = value;
        ++rotationWrites;
        PointPhysicsNode::setRotationalSpeed(value);
    }
};
}
struct FireDelayFixture::State
{
    Environment environment;
    // With +0x180 clear, AnimatedBundleTemplate's destructor calls manager
    // vtable +0x10 with field values at +0x184, then +0x188 (ELF 0x08167A88..0x08167AB5).
    // Its ctor needs ECCore events.
    // Keep both services alive until after ownerTemplate is destroyed.
    FireEnvironment services;
    GenericFireArmTemplate ownerTemplate;
    ReplayWeapon owner{&ownerTemplate};
    SingleFireCompTemplate objectTemplate;
    ReplayFire object{&objectTemplate};
    State() { object.setObject(&owner); object.WeaponComp::init(&owner); }
    // This owner has automatic storage. Mark it destroyed without adding its
    // address to the manager's deferred destruction queue; member teardown owns it.
    ~State() { owner.Object::destroy(false); }
};
FireDelayFixture::FireDelayFixture(int seed, const RandomDistribution& distribution) : m_state(new State)
{ inputs(seed, distribution); }
FireDelayFixture::~FireDelayFixture() { delete m_state; }
FireComp* FireDelayFixture::get() const { return &m_state->object; }
void FireDelayFixture::inputs(int seed, const RandomDistribution& distribution)
{
    m_state->owner.*member(OwnerSeed{}) = seed; // ELF owner +0x1C4
    m_state->objectTemplate.setFireStartDelay(distribution); // template +0x08..+0x14
}
unsigned int FireDelayFixture::randomState() const { return m_state->object.randomState(); }
GenericFireArm* FireDelayFixture::owner() const { return &m_state->owner; }
GenericFireArmTemplate* FireDelayFixture::ownerTemplate() const { return &m_state->ownerTemplate; }
FireCompTemplate* FireDelayFixture::componentTemplate() const { return &m_state->objectTemplate; }
void FireDelayFixture::playerAnswer(IPlayer* player)
{ m_state->owner.answer=player; m_state->owner.hasAnswer=true; }
struct ProjectileLifetimeFixture::State
{
    Environment environment;
    IBase* previousMaterials = materialManager;
    PhysicsNodeManager* previousNodes = physicsNodeManager;
    MaterialManager materials;
    PhysicsNodeManager nodes;
    GenericProjectileTemplate objectTemplate;
    ReplayProjectile* object;
    ReplayPointNode* physics;
    State()
    {
        // Real material cache, avoiding unrelated global material lookup in C1.
        materialManager = &materials;
        physicsNodeManager = &nodes;
        objectTemplate.m_field198 = materials.createMaterial("replay");
        object = new ReplayProjectile(&objectTemplate);
        physics = new ReplayPointNode;
        physics->setObject(object);
        object->setComponent(IID_IPhysicsNode, physics);
        physics->release(); // The real object owns the node from here.
    }
    ~State()
    {
        object->Object::destroy(true);
        delete object;
        physicsNodeManager = previousNodes;
        materialManager = previousMaterials;
    }
};
ProjectileLifetimeFixture::ProjectileLifetimeFixture(float launch, const RandomDistribution& distribution)
    : m_state(new State) { inputs(launch, distribution); }
ProjectileLifetimeFixture::~ProjectileLifetimeFixture() { delete m_state; }
GenericProjectile* ProjectileLifetimeFixture::get() const { return m_state->object; }
IPhysicsNode* ProjectileLifetimeFixture::physics() const { return m_state->physics; }
MaterialManager* ProjectileLifetimeFixture::materials() const { return &m_state->materials; }
GenericProjectileTemplate* ProjectileLifetimeFixture::objectTemplate() const { return &m_state->objectTemplate; }
void ProjectileLifetimeFixture::positionAnswers(const Vec3& (*position)(void*),int (*material)(void*),void* context)
{
    m_state->object->positionAnswer=position;
    m_state->object->materialAnswer=material;
    m_state->object->context=context;
}
bool ProjectileLifetimeFixture::lastPostMessage(IObject*& object, unsigned int& message, float& delay) const
{ return m_state->environment.anchor.lastPostMessage(object,message,delay); }
bool ProjectileLifetimeFixture::lastSpeedArgument(Vec3& value) const
{
    value = m_state->physics->speedArgument;
    return m_state->physics->speedWrites != 0;
}
bool ProjectileLifetimeFixture::lastRotationArgument(Vec3& value) const
{
    value = m_state->physics->rotationArgument;
    return m_state->physics->rotationWrites != 0;
}
void ProjectileLifetimeFixture::resetSpeedArguments()
{
    m_state->physics->speedWrites = 0;
    m_state->physics->speedArgument = Vec3{0,0,0};
    m_state->physics->rotationWrites = 0;
    m_state->physics->rotationArgument = Vec3{0,0,0};
}
unsigned int ProjectileLifetimeFixture::speedArgumentCount() const
{ return m_state->physics->speedWrites; }
void ProjectileLifetimeFixture::inputs(float launch, const RandomDistribution& distribution)
{
    m_state->object->*member(LaunchTime{}) = launch; // ELF +0x190
    m_state->objectTemplate.m_timeToLive = distribution; // template +0x184..+0x190
}
struct ParticleLifetimeFixture::State
{
    Environment environment;
    EventManager* previousEvents = eventManager;
    PhysicsNodeManager* previousNodes = physicsNodeManager;
    ResponsePhysicsManager* previousResponses = responsePhysicsManager;
    ObjectTemplateManager* previousTemplates = objectTemplateManager;
    EventManager events;
    PhysicsNodeManager nodes;
    ResponsePhysicsManager responses;
    ObjectTemplateManager* templates;
    ParticleTemplate objectTemplate;
    Particle* object;
    explicit State(const RandomDistribution& distribution)
    {
        eventManager = &events;
        physicsNodeManager = &nodes;
        responsePhysicsManager = &responses;
        templates = new ObjectTemplateManager;
        objectTemplateManager = templates;
        objectTemplate.m_timeToLive = distribution; // ELF template +0xB4
        object = new Particle(&objectTemplate);
    }
    ~State()
    {
        object->Object::destroy(true);
        delete object;
        delete templates;
        objectTemplateManager = previousTemplates;
        responsePhysicsManager = previousResponses;
        physicsNodeManager = previousNodes;
        eventManager = previousEvents;
    }
};
ParticleLifetimeFixture::ParticleLifetimeFixture(const RandomDistribution& distribution) : m_state(new State(distribution)) {}
ParticleLifetimeFixture::~ParticleLifetimeFixture() { delete m_state; }
Particle* ParticleLifetimeFixture::get() const { return m_state->object; }
float ParticleLifetimeFixture::lifetime() const { return m_state->object->*member(ParticleTTL{}); } // ELF +0x13C
void calculateRecoil(SoldierBasedRecoilComp& object, IGame* source, bool zoomed)
{
    IGame* previous = game;
    game = source;
    object.*member(RecoilZoom{}) = zoomed; // ELF +0x8C
    (object.*member(RecoilCalculate{}))();
    game = previous;
}
void recoilSamples(const SoldierBasedRecoilComp& object, float& pitch, float& yaw)
{
    pitch = object.*member(RecoilPitch{}); // ELF +0x90
    yaw = object.*member(RecoilYaw{}); // ELF +0x94
}
}
