// [TEMP] [CHOSEN, not recovered] Content-free template-release and entry-point fixtures.
// Production call order follows ELF 0x0832AEB0 and 0x08331E30.
#include "Core/Ids.h"
#include "Core/ClassManager.h"
#include "Core/EventManager.h"
#include "IO/Console/Console.h"
#include "Scene/Object/ToolObject/ObjectTemplateAdm.h"
#include "Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "Scene/Object/ObjectManager.h"
#include "Scene/Object/BinTreeCuller.h"
#include "Scene/Object/QuadTreeCuller.h"
#include "Game/Objects/Object.h"
#include "Game/Objects/ObjectTemplate.h"
#include "Game/Objects/TemplateLeaves.h"
#include "Game/Objects/IEntryPointObject.h"
#include "Geom/IScaleable.h"
#include <stdexcept>
#include <vector>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

using namespace dice::hfe;
namespace {
using Check = void (*)(bool, const char*);
Check verify;
std::vector<std::string> calls;

class Template : public world::ObjectTemplate
{
public:
    int refs = 1;
    unsigned int getClassID() const override { return 0x12345; }
    world::IObject* createObject() const override { throw std::runtime_error("unexpected creation"); }
    void addRef() override { ++refs; }
    int getRef() override { return refs; }
    void* queryInterface(unsigned int iid) const override
    {
        if (iid == IID_IBase || iid == world::IID_IObjectTemplate)
            return static_cast<world::IObjectTemplate*>(const_cast<Template*>(this));
        return nullptr;
    }
    int release() override
    {
        calls.push_back(getName());
        auto* manager = world::objectTemplateManager;
        verify(manager->getGlobalTemplateList()->size() == 2, "releases precede list clearing");
        verify(manager->getTemplate(getName()) == this, "releases precede name-index clearing");
        return --refs;
    }
};

class Factories : public ClassManager
{
public:
    Template* next = nullptr;
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        if (cid == world::CID_BinTreeCuller) return world::BinTreeCuller::create(iid, outer);
        if (cid == world::CID_QuadTreeCuller) return world::QuadTreeCuller::create(iid, outer);
        verify(cid == 0x12345 && iid == world::IID_IObjectTemplate && !outer, "template factory arguments");
        return static_cast<world::IObjectTemplate*>(next);
    }
};

// [TEMP] Exposes provenance by a retained ID after the production name index is cleared.
class Templates : public world::ObjectTemplateManager
{
public:
    using ObjectTemplateManager::getTemplate;
    world::IObjectTemplate* provenanceTemplate = nullptr;
    world::IObjectTemplate* getTemplate(const std::string& name) const override
    {
        return provenanceTemplate ? provenanceTemplate : ObjectTemplateManager::getTemplate(name);
    }
};

void deletion(Factories& factories)
{
    EventManager events;
    auto* previousEvents = eventManager;
    eventManager = &events;
    io::OldConsole console;
    auto* previousConsole = io::mainConsole;
    io::mainConsole = &console;
    {
        Templates manager;
        auto* previousManager = world::objectTemplateManager;
        world::objectTemplateManager = &manager;
        tool::ObjectTemplateAdm admin;
        admin.deleteAllTemplates();
        verify(manager.getGlobalTemplateList()->empty(), "empty template deletion");
        Template first, second, replacement;
        factories.next = &first;
        manager.createTemplate(0x12345, "first");
        factories.next = &second;
        manager.createTemplate(0x12345, "second");
        manager.registerTemplateClass(0x12345, "fixture");
        manager.setWorkingFolderAndFile("first", "objects/first.con");
        const unsigned int firstId = first.getId(), secondId = second.getId();
        calls.clear();
        admin.deleteAllTemplates();
        verify(calls == std::vector<std::string>({"first", "second"}), "template releases follow creation order");
        verify(first.refs == 0 && second.refs == 0, "one release per template");
        verify(manager.getGlobalTemplateList()->empty(), "global template list cleared");
        verify(!manager.getTemplate("FIRST") && !manager.getTemplate("second"), "template name index cleared");
        verify(manager.getTemplate(firstId) == &first && manager.getTemplate(secondId) == &second,
               "template ID index retains released pointers");
        verify(manager.getActiveObjectTemplate() == &second, "active template cursor retains released pointer");
        verify(manager.getClassNameFromTemplateClassID(0x12345) == "fixture", "registered classes retained");
        manager.provenanceTemplate = manager.getTemplate(firstId);
        verify(manager.getWorkingFolderAndFile("first") == "objects/first.con", "working-file provenance retained by ID");
        manager.provenanceTemplate = nullptr;
        admin.deleteAllTemplates();
        verify(calls.size() == 2, "repeated deletion does not release stale ID entries");
        factories.next = &replacement;
        manager.createTemplate(0x12345, "first");
        verify(replacement.getId() == secondId + 1, "template counter retained and name can be reused");
        verify(manager.getWorkingFolderAndFile("first").empty(), "new ID does not inherit old provenance");
        // The fixture owns the templates; the manager destructor only destroys indexes.
        world::objectTemplateManager = previousManager;
    }
    io::mainConsole = previousConsole;
    eventManager = previousEvents;
}

class Registry : public world::ObjectManager
{
public:
    std::map<unsigned int, world::IObject*> objects;
    const std::map<unsigned int, world::IObject*>& getAllRegisteredObjects() const override { return objects; }
    void unregisterObject(world::IObject*) override {}
};

class Scale : public geom::IScaleable
{
public:
    Vec3 value = {1, 2, 4};
    Vec3 second = {1, 1, 1};
    bool useSecond = false;
    mutable int reads = 0;
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 1; }
    void* queryInterface(unsigned int) const override { return nullptr; }
    const Vec3& getScale() const override
    {
        calls.push_back("getScale");
        return useSecond && reads++ % 2 ? second : value;
    }
    void setScale(const Vec3& next) override { calls.push_back("setScale"); value = next; }
};

#if defined(__i386__) || defined(__x86_64__)
// Direct x87 operations are an independent oracle for ELF 0x08331EB3..0x08331FE7.
float entryAxis(float radius, float axis, float current, bool zAxis = false)
{
    const float diameterOffset = 0.6f;
    float expansion;
    asm volatile("flds %1; fadd %%st(0), %%st; fsubs %2; fstps %0"
        : "=m"(expansion) : "m"(radius), "m"(diameterOffset) : "st");
    const float minimum = 0.05f;
    float expanded, factor;
    if (zAxis)
        asm volatile("flds %2; fadds %3; fsts %1; fdivs %3; flds %4; "
                     "fucomi %%st(1), %%st; fcmovbe %%st(1), %%st; fstp %%st(1); fstps %0"
            : "=m"(factor), "=m"(expanded) : "m"(expansion), "m"(axis), "m"(minimum) : "st", "cc");
    else
        asm volatile("flds %2; fadds %3; fsts %1; fdivs %3; flds %4; "
                     "fucomi %%st(1), %%st; fxch %%st(1); fcmovnbe %%st(1), %%st; fstps %0; fstp %%st(0)"
            : "=m"(factor), "=m"(expanded) : "m"(expansion), "m"(axis), "m"(minimum) : "st", "cc");
    float output;
    asm volatile("flds %1; fmuls %2; fstps %0"
        : "=m"(output) : "m"(factor), "m"(current) : "st");
    return output;
}
bool sameFloat(float a, float b)
{
    return (std::isnan(a) && std::isnan(b)) || std::memcmp(&a, &b, sizeof(a)) == 0;
}

#endif

class Entry : public world::Object, public world::IEntryPointObject
{
public:
    Scale scale;
    bool isEntry = true, scalable = true;
    unsigned int setMask = 0, clearMask = ~0u;
    explicit Entry(const world::IObjectTemplate* objectTemplate) : Object(objectTemplate)
    {
        m_flags = 0;
        m_objectCacheId = 0;
        m_isObjectDestroyed = true;
    }
    void cacheGeometry(bool cached) { m_geometry = cached ? &scale : nullptr; }
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 1; }
    void* queryInterface(unsigned int iid) const override
    {
        if (iid == world::IID_IEntryPointObject)
        {
            calls.push_back("entry");
            return isEntry ? static_cast<world::IEntryPointObject*>(const_cast<Entry*>(this)) : nullptr;
        }
        if (iid == world::IID_IObject)
        {
            calls.push_back("object");
            return static_cast<world::IObject*>(const_cast<Entry*>(this));
        }
        return nullptr;
    }
    IBase* queryComponent(unsigned int component, unsigned int iid) override
    {
        verify(component == geom::IID_IGeometry && iid == geom::IID_IScaleable, "entry-point component query");
        calls.push_back("scale");
        return scalable ? &scale : nullptr;
    }
    void updateFlags(unsigned int set, unsigned int clear) override
    {
        calls.push_back("flags");
        setMask = set; clearMask = clear;
    }
    bool enter(world::IPlayer*, int&) override { throw std::runtime_error("unexpected enter"); }
    bool exit(world::IPlayer*) override { throw std::runtime_error("unexpected exit"); }
    world::IPlayer* getPlayer() const override { throw std::runtime_error("unexpected player query"); }
    world::IPlayerControlObject* getLinkedPlayerControlObject() override { throw std::runtime_error("unexpected seat query"); }
};

#if defined(__i386__) || defined(__x86_64__)
void entryPrecision(tool::ObjectTemplateAdm& admin, Entry& entry, world::EntryPointTemplate& objectTemplate)
{
    const float maximum = std::numeric_limits<float>::max();
    const float infinity = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float values[] = {0, -0.0f, 1, -1, 0.6f, 0.05f, 3.1f, -2.7f,
        std::nextafter(std::ldexp(1.0f, -20), infinity), std::nextafter(std::ldexp(1.0f, 21), 0.0f),
        maximum, -maximum, std::numeric_limits<float>::denorm_min(), infinity, -infinity, nan};
    const int savedRounding = std::fegetround();
    entry.scale.useSecond = true;
    entry.scale.second = {1, 2, 4};
    for (int rounding : {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO})
    {
        std::fesetround(rounding);
        for (float radius : values)
            for (float axis : values)
            {
                objectTemplate.m_entryRadius = radius;
                entry.scale.value = {axis, axis, axis};
                entry.scale.reads = 0;
                const Vec3 expected = {entryAxis(radius, axis, 1), entryAxis(radius, axis, 2), entryAxis(radius, axis, 4, true)};
                calls.clear();
                admin.setShowEntryPoints(true);
                verify(sameFloat(entry.scale.value.x, expected.x)
                       && sameFloat(entry.scale.value.y, expected.y)
                       && sameFloat(entry.scale.value.z, expected.z), "entry-point x87 result in each rounding mode");
            }
    }
    std::fesetround(savedRounding);
    entry.scale.useSecond = false;
}
#endif

void entries()
{
    Registry registry;
    auto* previousManager = world::objectManager;
    auto* previousObjectManager = world::Object::mObjectManager;
    // The fixture supplies registry membership; object construction does not register itself.
    world::objectManager = nullptr;
    world::Object::mObjectManager = &registry;
    {
        world::EntryPointTemplate objectTemplate;
        objectTemplate.m_entryRadius = 2.3f;
        Entry entry(&objectTemplate);
        world::objectManager = &registry;
        tool::ObjectTemplateAdm admin;
        registry.objects[1] = &entry;
        entry.cacheGeometry(true);
        calls.clear();
        verify(admin.setShowEntryPoints(true), "entry-point setter returns true input");
        verify(calls == std::vector<std::string>({"entry", "object", "object", "scale", "getScale", "getScale",
                                                "setScale", "object", "object", "flags"}),
               "entry-point scaling, cached geometry lookup and repeated interface queries");
        verify(entry.scale.value.x == 5 && entry.scale.value.y == 6 && entry.scale.value.z == 8,
               "entry radius expands each sphere axis");
        verify(entry.setMask == 2 && entry.clearMask == 0, "entry-point object flag masks");
#if defined(__i386__) || defined(__x86_64__)
        entryPrecision(admin, entry, objectTemplate);
#endif
        entry.scalable = false;
        entry.cacheGeometry(false);
        calls.clear();
        verify(!admin.setShowEntryPoints(false), "entry-point setter returns false input");
        verify(calls == std::vector<std::string>({"entry", "object", "object", "scale", "object", "object", "object", "flags"}),
               "missing scale still performs fallback geometry query and sets flag when hiding");
        entry.isEntry = false;
        calls.clear();
        verify(admin.setShowEntryPoints(true) && calls == std::vector<std::string>({"entry"}), "non-entry objects skipped");
        registry.objects.clear();
        calls.clear();
        verify(!admin.setShowEntryPoints(false) && calls.empty(), "empty entry-point registry");
    }
    world::Object::mObjectManager = previousObjectManager;
    world::objectManager = previousManager;
}
}

void toolTemplateAdminChecks(void (*check)(bool, const char*))
{
    verify = check;
    Factories factories;
    auto* previousFactories = classManager;
    classManager = &factories;
    deletion(factories);
    entries();
    classManager = previousFactories;
}
