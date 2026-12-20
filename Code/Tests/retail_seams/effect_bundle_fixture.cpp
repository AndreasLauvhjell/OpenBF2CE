// [TEMP] [CHOSEN, not recovered] Only the environment is a fixture; all bundle
// construction, flags, effect updates and destruction execute production bodies.
#include "effect_bundle_fixture.h"
#include "../../BF2/Core/ClassManager.h"
#include "../../BF2/Core/Ids.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
#include "../../BF2/Scene/Object/BinTreeCuller.h"
#include "../../BF2/Scene/Object/QuadTreeCuller.h"
#include <cstdlib>
#include <cstdio>
namespace dice { namespace hfe { extern ClassManager* classManager; } }
namespace retail_seam {
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
struct CullerFactories : ClassManager
{
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        std::fprintf(stderr,"[FRONTIER] retail_seam::CullerFactories::createInstance cid=%u iid=%u\n",cid,iid);
        std::fflush(stderr);
        std::abort();
    }
};
struct ReplayBundle : EffectBundle
{
    explicit ReplayBundle(const EffectBundleTemplate* value) : EffectBundle(value) {}
    void speed(const Vec3& value, bool hasSpeed, float acceleration)
    { m_speed = value; m_hasSpeed = hasSpeed; m_maxAcceleration = acceleration; }
};
struct ReplayObjectManager : ObjectManager
{
    IObject* messageObject = nullptr;
    unsigned int messageId = 0;
    float messageDelay = 0;
    bool messageWritten = false;
    void postMessage(IObject* object, TemplateMessage message, float delay) override
    {
        messageObject = object;
        messageId = static_cast<unsigned int>(message);
        messageDelay = delay;
        messageWritten = true;
        ObjectManager::postMessage(object,message,delay);
    }
};
}
struct EffectBundleFixture::State
{
    ClassManager* previousClasses = classManager;
    ObjectManager* previousObjects = objectManager;
    ObjectManager* previousCache = Object::mObjectManager;
    CullerFactories factories;
    ReplayObjectManager* objects;
    ReplayBundle* bundle;
    explicit State(const EffectBundleTemplate* value)
    {
        classManager = &factories;
        objects = new ReplayObjectManager;
        objectManager = Object::mObjectManager = objects;
        bundle = new ReplayBundle(value);
    }
    ~State()
    {
        bundle->destroy(true);
        delete bundle;
        delete objects;
        objectManager = previousObjects;
        Object::mObjectManager = previousCache;
        classManager = previousClasses;
    }
};
EffectBundleFixture::EffectBundleFixture(const EffectBundleTemplate* value) : m_state(new State(value)) {}
EffectBundleFixture::~EffectBundleFixture() { delete m_state; }
EffectBundle* EffectBundleFixture::get() const { return m_state->bundle; }
void EffectBundleFixture::speed(const Vec3& value, bool hasSpeed, float acceleration)
{ m_state->bundle->speed(value, hasSpeed, acceleration); }
bool EffectBundleFixture::lastPostMessage(IObject*& object, unsigned int& message, float& delay) const
{
    object = m_state->objects->messageObject;
    message = m_state->objects->messageId;
    delay = m_state->objects->messageDelay;
    return m_state->objects->messageWritten;
}
}
