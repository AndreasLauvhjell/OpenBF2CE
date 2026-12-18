// Path attested by RendDX9 1.50 __FILE__ at10222978. Full instruction bodies read
// for tables10222938/102229F0, constructors101C4150/101C4380, update101C4180.
#ifdef BF2_IMAGE_RENDDX9
#include "EnvMapObject.h"
#include "EnvMapManager.h"
#include "../../../RendDX9Abi/BfMemory.h"
#include "../../../RendDX9Abi/Frontier.h"
#include <cfloat>
#include <cmath>
#include <new>
namespace dice { namespace hfe { namespace Rend {

// PE 0x101C4380
EnvMapObjectTemplate::EnvMapObjectTemplate(const std::string& name) : m_name(name)
{
    setSize(1.0f);
    setIsStatic(true);
}
// PE 0x101C4330: the constructor's two default stores through the virtual setters (setSize(1.0f)
// at slot +0x04, then setIsStatic(true) at slot +0x0C). [INFERRED] name; unreachable in 1.50: no
// code or data references.
void EnvMapObjectTemplate::resetDefaults()
{
    setSize(1.0f);
    setIsStatic(true);
}
const std::string& EnvMapObjectTemplate::getName() const { return m_name; }
void EnvMapObjectTemplate::setSize(float value) { m_size=value; }
float EnvMapObjectTemplate::getSize() const { return m_size; }
void EnvMapObjectTemplate::setIsStatic(bool flag) { m_isStatic=flag; }
bool EnvMapObjectTemplate::getIsStatic() const { return m_isStatic; }
EnvMapObjectTemplate::~EnvMapObjectTemplate() {}

// PE 0x101C4150
EnvMapObject::EnvMapObject(world::EditableEnvMapObject* owner)
    : m_enabled(true),m_owner(owner),m_entry(0),m_value10(1),m_count(0),m_limit(20)
{}
// PE 0x101C40E0
void EnvMapObject::setEnabled(bool enabled) { m_enabled=enabled; }
bool EnvMapObject::getEnabled() const { return m_enabled; }
unsigned int EnvMapObject::getCount() const { return m_count; }
EnvMapObject::~EnvMapObject() {} // Retail destructor does not clear/free the entry.

bool EnvMapObject::update(const Mat4& transform,EnvMapObjectTemplate* objectTemplate,float)
{
    // Shipped rounding order is Y, X, Z. The third transform argument is unused.
    const float y=static_cast<float>(std::floor(static_cast<double>(transform.m[13])));
    const Vec3 position={static_cast<float>(std::floor(static_cast<double>(transform.m[12]))),
        y,static_cast<float>(std::floor(static_cast<double>(transform.m[14])))};
    if(m_entry)
    {
        // 10037DC0 componentwise epsilon equality, including unordered refusal.
        if(!(std::fabs(m_entry->position.x-position.x)<=FLT_EPSILON &&
             std::fabs(m_entry->position.y-position.y)<=FLT_EPSILON &&
             std::fabs(m_entry->position.z-position.z)<=FLT_EPSILON))
            m_entry->position=position;
    }
    else if(m_count>=m_limit)
    {
        // [CHOSEN] Renderer diagnostic sink in place of the original Debug(type6)
        // stream at EnvMapObject.cpp:77; retain the shipped text and return branch.
        ::renddx9abi::logf("RendMisc/EnvMapSystem/EnvMapObject.cpp:77 Exceeding maximum amout of envMaps %u",m_limit);
    }
    else
    {
        void* const storage=::renddx9abi::engineAlloc(sizeof(EnvMapEntry));
        m_entry=storage ? new(storage) EnvMapEntry : 0;
        if(m_entry)
        {
            m_count=1;
            m_entry->flag=objectTemplate->getIsStatic();
            m_entry->position=position;
        }
    }
    return m_entry!=0;
}
void EnvMapObject::clear()
{
    static_cast<EnvMapManager*>(g_EnvMapManager)->removeEntry(m_entry);
    m_entry=0;
    m_count=0;
}
// PE 0x101C4120
void EnvMapObject::release()
{
    // 101C4120 repeats the clear operations directly, then makes the +18 call.
    static_cast<EnvMapManager*>(g_EnvMapManager)->removeEntry(m_entry);
    m_entry=0;
    m_count=0;
    static_cast<EnvMapManager*>(g_EnvMapManager)->queueRemoval(this);
}
} } }
#else
// The ELF world TU attests the basename EnvMapObject.cpp. Sharing this directory
// with the renderer implementation is [INFERRED] placement.
#include "EnvMapObject.h"
#include "IEnvMapManager.h"
#include "../../Game/Objects/Fx/EditableEnvMapObject.h"
#include "../../Game/Objects/TemplateLeaves.h"
#include "../../Core/ClassManager.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {
namespace {
// ELF 0x082019BD / 0x08201A7D: manager +0x14 receives the world object itself.
Rend::EnvMapObject* createWorldEnvMap(IBase* manager, EditableEnvMapObject* owner)
{
    return static_cast<Rend::IEnvMapManager*>(manager)->createObject(owner);
}
}

// ELF 8201920 / 82019E0.
EditableEnvMapObject::EditableEnvMapObject(const EnvMapTemplate* objectTemplate)
    : SimpleObject(objectTemplate), m_envMapObject(0)
{
    Object::updateFlags(0x1802, 0);
    IBase* manager = classManager->getSingleton(std::string("EnvMapManager"));
    if (manager) m_envMapObject = createWorldEnvMap(manager, this);
}

// ELF 8201AA0 / 8201AD0 / deleting 8201B00.
EditableEnvMapObject::~EditableEnvMapObject() {}

// ELF 8201B40: deliberately bypass SimpleObject::init.
void EditableEnvMapObject::init()
{
    Object::init();
    if (m_envMapObject)
    {
        Rend::EnvMapObjectTemplate* objectTemplate = static_cast<Rend::EnvMapObjectTemplate*>(
            static_cast<const EnvMapTemplate*>(m_template)->m_envMap);
        const Mat4& transform = getAbsoluteTransformation();
        m_envMapObject->update(transform, objectTemplate, 1.0f);
    }
}

// ELF 8201BB0: keep the pointer after release and bypass SimpleObject::destroy.
void EditableEnvMapObject::destroy(bool force)
{
    if (m_envMapObject) m_envMapObject->release();
    Object::destroy(force);
}

// ELF 8201BF0.
bool EditableEnvMapObject::makeScript(io::IStream* stream) { return Object::makeScript(stream); }

// ELF 8201C20: refresh only while the renderer has entries.
void EditableEnvMapObject::handleUpdate(float, unsigned int)
{
    if (m_envMapObject && m_envMapObject->getCount())
    {
        Rend::EnvMapObjectTemplate* objectTemplate = static_cast<Rend::EnvMapObjectTemplate*>(
            static_cast<const EnvMapTemplate*>(m_template)->m_envMap);
        const Mat4& transform = getAbsoluteTransformation();
        m_envMapObject->update(transform, objectTemplate, 1.0f);
    }
}

// ELF 8201C90.
void EditableEnvMapObject::handleVisualUpdate(float, float)
{
    if (m_envMapObject) m_envMapObject->setEnabled(true);
}

// ELF 82027E0.
Rend::EnvMapObject* EditableEnvMapObject::getEnvMapObject() const { return m_envMapObject; }
} } }
#endif
