// [TEMP] [CHOSEN, not recovered] Content-free manager and decal observers.
// Exercises ELF distribution edits and world-object construction without starting the game.
#include "Core/ClassManager.h"
#include "Core/Ids.h"
#include "Game/Objects/TemplateLeaves.h"
#include "Game/Objects/Fx/Decal.h"
#include "Game/Objects/Fx/DecalTemplate.h"
#include "Game/Objects/Fx/Emitter.h"
#include "Game/Objects/Fx/MeshParticleSystem.h"
#include "Game/Objects/Fx/NonScreenAlignedParticleSystem.h"
#include "Game/Objects/Fx/ParticleSystemEmitter.h"
#include "Game/Objects/Fx/SpriteParticleSystem.h"
#include "Game/Objects/Fx/TrailSystem.h"
#include "Game/Objects/Fx/ParticleSystemTemplates.h"
#include "Geom/DecalSystem/IDecalManager.h"
#include "Geom/ParticleSystem/ParticleSystemManager.h"
#include "Physics/ResponsePhysicsManager.h"
#include "Scene/Object/ObjectManager.h"
#include "Scene/Object/BinTreeCuller.h"
#include "Scene/Object/QuadTreeCuller.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world { extern ResponsePhysicsManager* responsePhysicsManager; }
} }
using namespace dice::hfe;
using namespace dice::hfe::world;

namespace {
int checks = 0, failures = 0;
void check(bool value, const char* text)
{
    ++checks;
    if (!value) { ++failures; std::fprintf(stderr, "FAIL %s\n", text); }
}

void distributions()
{
    EmitterTemplate value;
    typedef void (EmitterTemplate::*Setter)(ContRandDist, float, float, bool);
    const Setter normalized[] = { &EmitterTemplate::setIntensity, &EmitterTemplate::setDelay,
                                 &EmitterTemplate::setTimeToLive };
    RandomDistribution* fields[] = { &value.m_intensity, &value.m_delay, &value.m_timeToLive };
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    const struct { float value, variation, lower, upper; } endpoints[] = {
        { 4, -2, 2, 4 }, { -4, -2, 0, 2 }, { 2, 4, 2, 4 }, { 2, -2, 2, 2 },
        { -0.0f, -0.0f, -0.0f, 0.0f }, { 0.0f, -0.0f, 0.0f, 0.0f },
        { nan, 2, nan, 2 }, { 2, -nan, 2, nan },
        { -infinity, -2, 0, 2 }, { 2, -infinity, 2, infinity },
        { infinity, -2, 2, infinity }, { infinity, -infinity, infinity, infinity }
    };
    const auto sameFloat = [](float actual, float expected) {
        return std::isnan(expected) ? std::isnan(actual) :
            actual == expected && std::signbit(actual) == std::signbit(expected);
    };
    for (const auto& endpointsCase : endpoints)
    {
        float lower = endpointsCase.value, upper = endpointsCase.variation;
        clipParams(lower, upper);
        check(sameFloat(lower, endpointsCase.lower) && sameFloat(upper, endpointsCase.upper),
              "clipParams clamps, takes magnitude and orders only ordered unequal endpoints");
        for (int i = 0; i < 3; ++i)
        {
            fields[i]->random.m_seed = 17 + i;
            for (bool relative : { false, true })
            {
                fields[i]->relative = true;
                (value.*normalized[i])(CRD_UNIFORM, endpointsCase.value,
                                       endpointsCase.variation, relative);
                check(fields[i]->distribution == CRD_UNIFORM &&
                      sameFloat(fields[i]->value, endpointsCase.lower) &&
                      sameFloat(fields[i]->variation, endpointsCase.upper) &&
                      !fields[i]->relative && fields[i]->random.m_seed == 17u + i,
                      "emitter setter normalizes endpoints, disables relative sampling and preserves seed");
            }
        }
    }
    float aliased = -4;
    clipParams(aliased, aliased);
    check(aliased == 0 && !std::signbit(aliased), "clipParams supports aliased endpoints");
    aliased = -0.0f;
    clipParams(aliased, aliased);
    check(aliased == 0 && !std::signbit(aliased), "aliased zero receives the magnitude store");
    const Setter signedSetters[] = {
        &EmitterTemplate::setRelativePositionInDof, &EmitterTemplate::setRelativePositionInUp,
        &EmitterTemplate::setRelativePositionInRight, &EmitterTemplate::setPositionalSpeedInDof,
        &EmitterTemplate::setPositionalSpeedInUp, &EmitterTemplate::setPositionalSpeedInRight,
        &EmitterTemplate::setRotationalSpeedInDof, &EmitterTemplate::setRotationalSpeedInUp,
        &EmitterTemplate::setRotationalSpeedInRight };
    for (int i = 0; i < 9; ++i)
    {
        RandomDistribution& field = i < 3 ? value.m_relativePosition[i] :
            i < 6 ? value.m_positionalSpeed[i - 3] : value.m_rotationalSpeed[i - 6];
        field.random.m_seed = 20 + i;
        (value.*signedSetters[i])(CRD_NORMAL, -5 - i, -7 - i, true);
        check(field.distribution == CRD_NORMAL && field.value == -5 - i &&
              field.variation == -7 - i && field.relative && field.random.m_seed == 20u + i,
              "axis setter preserves signed parameters, relative sampling and seed");
    }
}

void curves()
{
    EmitterTemplate value;
    value.setIntensityOverTime(0, -2);
    check(value.m_intensityOverTime.m_samples[50] == 2 &&
          value.m_intensityOverTime.m_samples[101] == 2,
          "one emitter intensity key extends through the final sample");
    value.setIntensityOverTime(100, -6);
    check(value.m_intensityOverTime.m_samples[0] == 2 &&
          value.m_intensityOverTime.m_samples[50] == 4 &&
          value.m_intensityOverTime.m_samples[100] == 6 &&
          value.m_intensityOverTime.m_samples[101] == 2,
          "intensity key 100 interpolates absolute keys and retains the earlier tail");
    value.setIntensityOverTime(101, -0.0f);
    check(!std::signbit(value.m_intensityOverTime.m_samples[101]) &&
          (value.m_intensityOverTime.m_authored[3] & 32), "curve accepts key 101 and clears its sign");
    value.setIntensityOverTime(31, -3); value.setIntensityOverTime(32, -4);
    check((value.m_intensityOverTime.m_authored[0] & 0x80000000u) &&
          (value.m_intensityOverTime.m_authored[1] & 1), "authored keys cross the mask word boundary");
    const OverTimeDistribution before = value.m_intensityOverTime;
    value.setIntensityOverTime(-1, 7); value.setIntensityOverTime(102, 8);
    value.clearIntensityOverTime(-1, 10); value.clearIntensityOverTime(10, 102);
    value.clearIntensityOverTime(10, 9);
    check(std::memcmp(&before, &value.m_intensityOverTime, sizeof(before)) == 0,
          "invalid intensity edits preserve the entire distribution");
    value.clearIntensityOverTime(31, 32);
    check(!(value.m_intensityOverTime.m_authored[0] & 0x80000000u) &&
          !(value.m_intensityOverTime.m_authored[1] & 1), "clear removes both boundary bits");
    value.clearIntensityOverTime(0, 100);
    check(value.m_intensityOverTime.m_samples[100] == 1.0f / 101.0f &&
          value.m_intensityOverTime.m_samples[101] == 0 &&
          (value.m_intensityOverTime.m_authored[3] & 32), "clear regenerates after every key removal");
    value.clearIntensityOverTime(101, 101);
    check(value.m_intensityOverTime.m_samples[101] == 1 &&
          value.m_intensityOverTime.m_authored[3] == 0, "clear includes upper endpoint and restores default");
}

struct ParticleManager : geom::IParticleSystemManager
{
    // Opaque identity tokens: these pointers are forwarded and compared, never dereferenced.
    int token;
    geom::IParticleSystemInstance* result = reinterpret_cast<geom::IParticleSystemInstance*>(&token);
    geom::IParticleSystemTemplate* descriptor = 0;
    unsigned int creates = 0, removes = 0;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    void reserved_reacquireWindManager() override { std::abort(); }
    geom::IParticleSystemInstance* createInstance(geom::IParticleSystemTemplate* value) override
    { ++creates; descriptor = value; return result; }
    void removeInstance(geom::IParticleSystemInstance*) override { ++removes; }
    geom::IParticleSystemTemplate* createParticleSystem(int, const std::string&) override { std::abort(); }
    void removeParticleSystem(geom::IParticleSystemTemplate*) override { std::abort(); }
    void reserved_releaseAllInstances() override { std::abort(); }
    void update(float) override { std::abort(); }
    void onPathDraw(bool, bool) override { std::abort(); }
    void resetStats() override { std::abort(); }
    void togglePause() override { std::abort(); }
    geom::ParticleSystemInstanceList* getInstances() override { std::abort(); }
    void applySettings(const geom::ParticleSystemSettings*) override { std::abort(); }
    void reserved_clearInternalVector() override { std::abort(); }
};

// Synthetic implementation of the decal contract; virtual order follows RendDX9 table 10221860.
struct DecalClient
{
    unsigned int count = 0, adds = 0, queries = 0, visibles = 0, releases = 0;
    void* descriptor = 0;
    const Mat4* transform = 0;
    virtual ~DecalClient() {}
    virtual void setShadowRecord(void*) { std::abort(); }
    virtual void* getShadowRecord() const { std::abort(); }
    virtual void setVisible(bool value) { check(value, "visual update makes decal visible"); ++visibles; }
    virtual bool isVisible() const { std::abort(); }
    virtual void clear() { std::abort(); }
    virtual unsigned int add(const Mat4* matrix, void* value, float scale, void* mesh, void* face)
    {
        check(scale == 1 && !mesh && !face, "editable decal submits unit scale and no collision data");
        ++adds; ++count; descriptor = value; transform = matrix; return 7;
    }
    virtual void remove(unsigned int) { std::abort(); }
    virtual unsigned int getNumDecals() { ++queries; return count; }
    virtual bool update(float) { std::abort(); }
    virtual void release() { ++releases; }
};

struct DecalManager : geom::IDecalManager
{
    DecalClient* result = 0;
    unsigned int creates = 0;
    void* owner = 0;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    void reserved10() override { std::abort(); }
    void* createClient(void* value) override { ++creates; owner = value; return result; }
    void enqueue(void*) override { std::abort(); }
    geom::IDecalTemplate* addTemplate(const std::string&) override { std::abort(); }
    void reserved20(void*) override { std::abort(); }
    void addInstance(void*) override { std::abort(); }
    void removeInstance(void*) override { std::abort(); }
    void resetPool() override { std::abort(); }
    void update(float) override { std::abort(); }
    void setTimeToLive(float) override { std::abort(); }
    float getTimeToLive() const override { std::abort(); }
    void setFadeDistance(float) override { std::abort(); }
    float getFadeDistance() const override { std::abort(); }
    void setStartFadePercentageOfFadeDistance(float) override { std::abort(); }
    float getStartFadePercentageOfFadeDistance() const override { std::abort(); }
    void setFadeOutAtPercentageOfTimeToLive(float) override { std::abort(); }
    float getFadeOutAtPercentageOfTimeToLive() const override { std::abort(); }
    void reserved54() override { std::abort(); }
};

struct Services : ClassManager
{
    ParticleManager* particles = 0;
    DecalManager* decals = 0;
    unsigned int lookups = 0;
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        std::abort();
    }
    IBase* getSingleton(const std::string& name) override
    {
        ++lookups;
        if (name == "ParticleSystemManager") return particles;
        if (name == "DecalManager") return decals;
        std::abort();
    }
};

template<class Base> struct Descriptor : Base
{
    void attach(geom::IParticleSystemTemplate* value) { this->m_impl = value; }
};

template<class System, class Template> void construction(Services& services, unsigned int cid)
{
    Descriptor<Template> objectTemplate;
    services.particles = 0;
    {
        const unsigned int before = services.lookups;
        System value(&objectTemplate);
        check(!value.getParticleSystemInstance() && value.getClassID() == cid &&
              (value.getFlags() & 0x1802) == 0x1802 && services.lookups == before + 1,
              "particle constructor retains class identity and flags without a renderer manager");
        value.destroy(false);
    }
    ParticleManager manager;
    services.particles = &manager;
    int token;
    geom::IParticleSystemTemplate* descriptor = reinterpret_cast<geom::IParticleSystemTemplate*>(&token);
    objectTemplate.attach(descriptor);
    {
        System value(&objectTemplate);
        check(manager.creates == 1 && manager.descriptor == descriptor &&
              value.getParticleSystemInstance() == manager.result,
              "particle constructor forwards the descriptor and stores the manager result");
        // Satisfy Object's teardown precondition without consuming the opaque renderer token.
        value.Object::destroy(false);
    }
    check(manager.removes == 0, "particle destructor leaves renderer instance removal to destroy");
    manager.result = 0;
    objectTemplate.attach(0);
    {
        System value(&objectTemplate);
        check(manager.creates == 2 && !manager.descriptor && !value.getParticleSystemInstance(),
              "particle constructor forwards a null descriptor and accepts a null instance");
        value.destroy(false);
    }
    services.particles = 0;
    check(objectTemplate.createObject() == 0, "dedicated particle factory retains its null result");
}

struct Decal : EditableDecal
{
    explicit Decal(const DecalTemplate* value) : EditableDecal(value) {}
    mutable DecalClient* replacement = 0;
    DecalTemplate* editedTemplate = 0;
    geom::IDecalTemplate* changedDescriptor = 0;
    const Mat4& getVisualAbsoluteTransformation() const override
    {
        if (replacement) const_cast<Decal*>(this)->m_decalObject = replacement;
        if (editedTemplate) editedTemplate->m_decal = changedDescriptor;
        return Mat4::getIdentity();
    }
};

void decals(Services& services)
{
    DecalTemplate objectTemplate;
    {
        Decal value(&objectTemplate);
        check(!value.getDecalObject() && (value.getFlags() & 0x1802) == 0x1802 &&
              value.getVisualBoundingRadius() == 0.1f, "editable decal defaults without a renderer manager");
        value.init(); value.handleUpdate(1, 0); value.handleVisualUpdate(1, 0); value.destroy(false);
        check(value.isObjectDestroyed(), "null renderer decal follows base destruction");
    }
    DecalManager manager;
    DecalClient first, second;
    manager.result = &first;
    services.decals = &manager;
    int token, replacementToken;
    geom::IDecalTemplate* descriptor = reinterpret_cast<geom::IDecalTemplate*>(&token);
    objectTemplate.m_decal = descriptor;
    {
        Decal value(&objectTemplate);
        check(manager.creates == 1 && manager.owner == &value && value.getDecalObject() == &first,
              "decal constructor supplies its owner and retains the renderer client");
        value.init();
        check(first.adds == 1 && first.descriptor == descriptor && first.transform == &Mat4::getIdentity(),
              "decal init submits the template and visual transform");
        value.handleUpdate(1, 0);
        check(first.queries == 1 && first.adds == 1, "nonempty decal is not resubmitted");
        first.count = 0;
        value.replacement = &second;
        value.editedTemplate = &objectTemplate;
        value.changedDescriptor = reinterpret_cast<geom::IDecalTemplate*>(&replacementToken);
        value.handleUpdate(1, 0);
        check(first.queries == 2 && second.adds == 1 && second.descriptor == descriptor,
              "empty decal reloads the client after transform lookup and retains the earlier descriptor");
        value.handleVisualUpdate(1, 0);
        check(second.visibles == 1, "visual update reaches the replacement renderer client");
        value.destroy(false);
        check(second.releases == 1 && value.isObjectDestroyed() && value.getDecalObject() == &second,
              "decal destroy releases the renderer before base destruction without clearing it");
    }
    check(first.releases == 0 && second.releases == 1, "decal destructor does not release a second time");
    services.decals = 0;
}
}

int checkTailParticles()
{
    ClassManager* previousServices = classManager;
    ResponsePhysicsManager responses;
    ResponsePhysicsManager* previousResponses = responsePhysicsManager;
    responsePhysicsManager = &responses;
    Services services;
    classManager = &services;
    {
        ObjectManager manager;
        objectManager = &manager;
        distributions(); curves();
        construction<MeshParticleSystem, MeshParticleSystemTemplate>(services, CID_MeshParticleSystem);
        construction<NonScreenAlignedParticleSystem, NonScreenAlignedParticleSystemTemplate>(services,
            CID_NonScreenAlignedParticleSystem);
        construction<ParticleSystemEmitter, ParticleSystemEmitterTemplate>(services, CID_ParticleSystemEmitter);
        construction<SpriteParticleSystem, SpriteParticleSystemTemplate>(services, CID_SpriteParticleSystem);
        construction<TrailSystem, TrailSystemTemplate>(services, CID_TrailSystem);
        decals(services);
        objectManager = 0;
        Object::mObjectManager = 0;
    }
    responsePhysicsManager = previousResponses;
    classManager = previousServices;
    std::printf("decals/emitters/particle systems: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
