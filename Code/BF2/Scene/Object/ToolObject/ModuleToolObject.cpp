// Object and template console bindings used by level scripts and editor controls.
// Dispatches through objectTemplateAdm. Preserve registered command spelling and argument conversion.
// [FRONTIER] Unimplemented editor bindings remain marked at their declarations/bodies.
#include "../../../Core/ConsoleObjectMacro.h"
#include "../ObjectTemplateUtil.h"                        // the two _ptrproxy types
#include "../ObjectTypes/Base/ObjectTemplateManager.h"    // the argc-0 arm's active template
#include "../ObjectManager.h"                             // the message rows' argc-0 active object
#include "ObjectTemplateAdm.h"
#include "../../../Game/Objects/IObject.h"                // world::IObject* in the executors

#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace tool {

namespace {
// Stands in for the original's file-scope list (ELF 0x8B1EF24).
const char* const kToolObjectConsoleTag = "tool.moduleToolObject";
bool consoleSaveAllObjects(std::string path)
{ return objectTemplateAdm.saveAllObjects(path, false, false, false); }
bool consoleLoadAllObjects(std::string file)
{ return objectTemplateAdm.loadAllObjects(file, "level/"); }
Vec3 consoleSetObjectToGround(world::IObject_ptrproxy object)
{ return objectTemplateAdm.setObjectToGround(object.ptr); }
bool consoleSaveTemplate(const world::IObjectTemplate* objectTemplate)
{ return objectTemplateAdm.saveTemplate(objectTemplate, "object/"); }
bool consoleSaveAllTemplates()
{ return objectTemplateAdm.saveAllTemplates(ObjectTemplateAdm::mDefaultSaveObjectTemplateFile); }
bool consoleLoadAllTemplates()
{ return objectTemplateAdm.loadAllTemplates("ObjectTemplates.con", "object/"); }
bool consoleSaveAllTemplatesAndObjects()
{
    return objectTemplateAdm.saveAllTemplatesAndObjects(ObjectTemplateAdm::mDefaultSaveObjectFile,
                                                       ObjectTemplateAdm::mDefaultSaveObjectTemplateFile);
}
bool consoleLoadAllTemplatesAndObjects()
{ return objectTemplateAdm.loadAllTemplatesAndObjects("Objects.con", "level/", "ObjectTemplates.con", "object/"); }
void consoleQuickReloadTemplate(world::IObjectTemplate_ptrproxy objectTemplate)
{ objectTemplateAdm.quickReloadTemplate(objectTemplate.ptr); }
void consoleQuickReloadActiveTemplate()
{ objectTemplateAdm.quickReloadActiveTemplate(world::objectTemplateManager->getActiveObjectTemplate()); }
std::string consoleGetActiveLayer() { return ObjectTemplateAdm::mActiveLayer; }
int consoleGetActiveLayerId() { return ObjectTemplateAdm::mActiveLayerId; }
void consoleRenameLayer(std::string name, std::string existing = ObjectTemplateAdm::mActiveLayer)
{ objectTemplateAdm.renameLayer(name, existing); }
int consoleSaveTemplateTreeStructure(std::string name, std::string path)
{ return objectTemplateAdm.saveTemplateTreeStructure(name, path); }
int consoleSaveFolderToArchive(std::string path, bool first, bool second)
{ return objectTemplateAdm.saveFolderToArchive(path, first, second); }
world::IObjectTemplate_ptrproxy consoleGetActiveObjectTemplate()
{
    world::IObjectTemplate_ptrproxy result;
    result.ptr = world::objectTemplateManager->getActiveObjectTemplate();
    return result;
}
world::IObject_ptrproxy consoleGetActiveObject()
{ return world::IObject_ptrproxy(world::objectManager->getActiveObject()); }
} // namespace

BF2_CONSOLE_OBJECT("Object", 2, 0)

// Creates from the active template or explicit template/position/rotation arguments (0..3).
// Handled calls return an object proxy; other counts leave return state untouched.
// Arguments use guarded static proxy/Vec3 storage and one-based conversion indices.
namespace {
// Written out rather than through BF2_CC_HEAD/tail (which key the class name to __LINE__ and only
// hold together inside a single-line macro): the same field set, the same conversion-flag loop,
// the same self-registration - the generator's shape for a 0..3-argument, proxy-returning method.
class ConsoleClass125 : public ::dice::hfe::ConsoleObjectBaseImpl
{
public:
    ConsoleClass125()
    {
        m_objectName     = ::dice::hfe::consoleDefaultName();
        m_access         = ::dice::hfe::consoleDefaultAccess();
        m_category       = ::dice::hfe::consoleDefaultCategory();
        m_functionName   = "create";
        m_type           = 0;
        m_minNoArgs      = 0;
        m_maxNoArgs      = 3;
        m_returnType     = "world::IObject_ptrproxy";
        m_hasReturnValue = false;
        m_isDynamic      = false;                                    // +0xA1 = 0 in this TU
        m_argTypes[0]    = "world::IObjectTemplate_ptrproxy";
        m_argTypes[1]    = "Vec3";
        m_argTypes[2]    = "Vec3";
        for (int i = 0; i < 3; ++i)
            m_argNeedsConversion[i] = (std::string(m_argTypes[i]) == "std::string") ? 0 : -1;
        ::dice::hfe::consoleBindingList(kToolObjectConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    // ELF 0x08802EE0, client 0x007163AC, dedicated PE 0x006D1D90: own proxy/vector inputs
    // before publishing the result flag and entering the administrator's factory path.
    virtual void executeObjectMethod()
    {
        world::IObject* object;
        switch (m_argCount)
        {
        case 0:
            m_hasReturnValue = true;
            object = objectTemplateAdm.createObject(world::objectTemplateManager->getActiveObjectTemplate());
            break;
        case 1: {
            const world::IObjectTemplate_ptrproxy objectTemplate = BF2_CC_ARG(world::IObjectTemplate_ptrproxy, 0);
            m_hasReturnValue = true;
            object = objectTemplateAdm.createObject(objectTemplate.ptr);
            break;
        }
        case 2: {
            const world::IObjectTemplate_ptrproxy objectTemplate = BF2_CC_ARG(world::IObjectTemplate_ptrproxy, 0);
            const Vec3 position = BF2_CC_ARG(Vec3, 1);
            m_hasReturnValue = true;
            object = objectTemplateAdm.createObject(objectTemplate.ptr, position);
            break;
        }
        case 3: {
            const world::IObjectTemplate_ptrproxy objectTemplate = BF2_CC_ARG(world::IObjectTemplate_ptrproxy, 0);
            const Vec3 position = BF2_CC_ARG(Vec3, 1);
            const Vec3 rotation = BF2_CC_ARG(Vec3, 2);
            m_hasReturnValue = true;
            object = objectTemplateAdm.createObject(objectTemplate.ptr, position, rotation);
            break;
        }
        default:
            return;
        }
        m_returnValue.ptr = object;
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(world::IObjectTemplate_ptrproxy, 1)
        BF2_CC_CONVERT(Vec3, 2)
        BF2_CC_CONVERT(Vec3, 3)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    world::IObject_ptrproxy m_returnValue;               // +0xA4
};
static ConsoleClass125 s_consoleClass125;
} // namespace

// Object.active (ELF ConsoleClass131 at 0xacad70, executor 0xac1d60; PE ctor 0x71647D): a get/set
// property over the active object. A name or `id<n>` resolves through the proxy; selecting an object
// also selects its template through the adm's activateObject. Its command name is the "active" tail
// of the shared "is active" literal.
namespace {
class ConsoleClassObjectActive : public ::dice::hfe::ConsoleObjectBaseImpl
{
public:
    ConsoleClassObjectActive()
    {
        m_objectName     = ::dice::hfe::consoleDefaultName();
        m_access         = ::dice::hfe::consoleDefaultAccess();
        m_category       = ::dice::hfe::consoleDefaultCategory();
        m_functionName   = "active";
        m_type           = 1;
        m_minNoArgs      = 0;
        m_maxNoArgs      = 1;
        m_returnType     = "world::IObject_ptrproxy";
        m_hasReturnValue = false;
        m_isDynamic      = false;
        m_argTypes[0]    = "world::IObject_ptrproxy";
        m_argNeedsConversion[0] = (std::string(m_argTypes[0]) == "std::string") ? 0 : -1;
        ::dice::hfe::consoleBindingList(kToolObjectConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        if (m_argCount == 1)
        {
            m_hasReturnValue = false;
            objectTemplateAdm.setActiveObject(BF2_CC_ARG(world::IObject_ptrproxy, 0).ptr);
        }
        else if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue.ptr = world::objectManager->getActiveObject();
        }
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        if (index == 1)
        {
            static world::IObject_ptrproxy s;
            std::istringstream in(value);
            in >> s;
            m_args[0] = reinterpret_cast<std::string*>(&s);
        }
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    world::IObject_ptrproxy m_returnValue;
};
static ConsoleClassObjectActive s_consoleClassObjectActive;
} // namespace

// Object.info (dedicated PE ctor 0x6D2050, executor 0x6D21B0, gate 0x4921F0 = always active): one
// getObjectInfo row for the named or active object. No argument dumps objectManager's active object;
// a proxy dumps that object (a null proxy prints the shipped "No object").
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(info, objectTemplateAdm.getObjectInfo, std::string, true,
                                         world::IObject_ptrproxy,
                                         world::objectManager->getActiveObject(), kToolObjectConsoleTag)

// Object.delete (ELF ConsoleClass133 at 0xaca990, executor 0xac2dc0): deletes the named or active
// object through ObjectTemplateAdm::deleteObject.
namespace {
class ConsoleClassObjectDelete : public ::dice::hfe::ConsoleObjectBaseImpl
{
public:
    ConsoleClassObjectDelete()
    {
        m_objectName     = ::dice::hfe::consoleDefaultName();
        m_access         = ::dice::hfe::consoleDefaultAccess();
        m_category       = ::dice::hfe::consoleDefaultCategory();
        m_functionName   = "delete";
        m_type           = 0;
        m_minNoArgs      = 0;
        m_maxNoArgs      = 1;
        m_returnType     = "void";
        m_hasReturnValue = false;
        m_isDynamic      = false;
        m_argTypes[0]    = "world::IObject_ptrproxy";
        m_argNeedsConversion[0] = (std::string(m_argTypes[0]) == "std::string") ? 0 : -1;
        ::dice::hfe::consoleBindingList(kToolObjectConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        world::IObject* object = (m_argCount == 1)
            ? BF2_CC_ARG(world::IObject_ptrproxy, 0).ptr
            : world::objectManager->getActiveObject();
        objectTemplateAdm.deleteObject(object);
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        if (index == 1)
        {
            static world::IObject_ptrproxy s;
            std::istringstream in(value);
            in >> s;
            m_args[0] = reinterpret_cast<std::string*>(&s);
        }
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
static ConsoleClassObjectDelete s_consoleClassObjectDelete;
} // namespace

// ELF ConsoleClass134/135, executors 0x088040F0/0x088044C0: deleteAll advertises a string
// but discards the void result; list publishes the administrator's text.
BF2_CONSOLE_METHOD_0_DISCARD_STATIC_ACTIVE(deleteAll, objectTemplateAdm.deleteAllObjects,
                                          std::string, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(list, objectTemplateAdm.listObjects,
                                       std::string, true, kToolObjectConsoleTag)

// Object.printScript (ELF ConsoleClass136 at 0xaca680, executor 0xaca580): the object's creation
// script as console text. argc 0 serialises the active object; argc 1 the parsed proxy.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(printScript, objectTemplateAdm.printObjectCreationScript,
                                         std::string, true, world::IObject_ptrproxy,
                                         world::objectManager->getActiveObject(), kToolObjectConsoleTag)

// Object.listObjectsOfTemplate (ELF ConsoleClass195 at 0xac7660, executor 0xac7560): every grid
// object whose template pointer matches the named or active template, one row per line.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(listObjectsOfTemplate, objectTemplateAdm.listObjectsOfTemplate,
                                         std::string, true, world::IObjectTemplate_ptrproxy,
                                         world::objectTemplateManager->getActiveObjectTemplate(),
                                         kToolObjectConsoleTag)

// Starts/stops the active object or an explicitly parsed object proxy; publishes no return value.
// Parse directly into the shared static proxy: failed extraction still replaces its pointer.
// A temporary-and-commit conversion would incorrectly retain the previous target.
// Explicit ConsoleClass138..141 names share the macro-generated namespace; avoid line-number
// collisions with BF2_CC_NAME registrations when editing this file.
#define BF2_TOOL_OBJECT_MESSAGE_ROW(ClassName, fnLiteral, admTarget)                               \
namespace {                                                                                        \
class ClassName : public ::dice::hfe::ConsoleObjectBaseImpl                                        \
{                                                                                                  \
public:                                                                                            \
    ClassName()                                                                                    \
    {                                                                                              \
        m_objectName     = ::dice::hfe::consoleDefaultName();                                      \
        m_access         = ::dice::hfe::consoleDefaultAccess();                                    \
        m_category       = ::dice::hfe::consoleDefaultCategory();                                  \
        m_functionName   = (fnLiteral);                                                            \
        m_type           = 0;                                                                      \
        m_minNoArgs      = 0;                                                                      \
        m_maxNoArgs      = 1;                                                                      \
        m_returnType     = "void";                                                                 \
        m_hasReturnValue = false;                                                                  \
        m_isDynamic      = false;                                  /* +0xA1 = 0 in this TU */      \
        m_argTypes[0]    = "world::IObject_ptrproxy";                                              \
        m_argNeedsConversion[0] = (std::string(m_argTypes[0]) == "std::string") ? 0 : -1;         \
        ::dice::hfe::consoleBindingList(kToolObjectConsoleTag).push_back(this);                    \
    }                                                                                              \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 0)                                                                       \
        {                                                                                          \
            m_hasReturnValue = false;                                                              \
            objectTemplateAdm.admTarget(world::objectManager->getActiveObject());                  \
        }                                                                                          \
        else if (m_argCount == 1)                                                                  \
        {                                                                                          \
            m_hasReturnValue = false;                                                              \
            objectTemplateAdm.admTarget(BF2_CC_ARG(world::IObject_ptrproxy, 0).ptr);               \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        if (index == 1)                                                                            \
        {                                                                                          \
            static world::IObject_ptrproxy s;                                                      \
            std::istringstream in(value);                                                          \
            in >> s;                                                                               \
            m_args[0] = reinterpret_cast<std::string*>(&s);                                        \
        }                                                                                          \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static ClassName s_##ClassName;                                                                    \
}

BF2_TOOL_OBJECT_MESSAGE_ROW(ConsoleClass138, "start",      start)
BF2_TOOL_OBJECT_MESSAGE_ROW(ConsoleClass139, "stop",       stop)
BF2_TOOL_OBJECT_MESSAGE_ROW(ConsoleClass140, "forceStart", forceStart)
BF2_TOOL_OBJECT_MESSAGE_ROW(ConsoleClass141, "forceStop",  forceStop)
#undef BF2_TOOL_OBJECT_MESSAGE_ROW

// ELF ConsoleClass142/143, executors 0x088065E0/0x08806BE0: optional filenames;
// saving uses the mutable default, loading defaults to Objects.con under level/.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(saveAll, consoleSaveAllObjects, bool, true, std::string,
                                        ObjectTemplateAdm::mDefaultSaveObjectFile, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(loadAll, consoleLoadAllObjects, bool, true, std::string,
                                        std::string("Objects.con"), kToolObjectConsoleTag)
// ELF ConsoleClass144/145, executors 0x088072B0/0x088078D0: required proxy/position, Vec3 result.
BF2_CONSOLE_METHOD_1_RET_STATIC_ACTIVE(setObjectToGround, consoleSetObjectToGround, Vec3, true,
                                       world::IObject_ptrproxy, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_1_RET_STATIC_ACTIVE(getGroundPos, objectTemplateAdm.getGroundPos, Vec3, true,
                                       Vec3, kToolObjectConsoleTag)

// Selects an active template from class name and template arguments. The class lookups
// are performed but their results are discarded; activeSafe does not enforce class equality.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

// Gets or selects the active template through a guarded proxy.
// No argument returns its name or NoObjectTemplate; an unknown name clears the active cursor.
// Uses the one-argument administrator setter and ignores its result; extraction writes the proxy directly.
namespace {
class ConsoleClass150 : public ::dice::hfe::ConsoleObjectBaseImpl
{
public:
    ConsoleClass150()
    {
        m_objectName     = ::dice::hfe::consoleDefaultName();
        m_access         = ::dice::hfe::consoleDefaultAccess();
        m_category       = ::dice::hfe::consoleDefaultCategory();
        m_functionName   = "active";
        m_type           = 1;
        m_minNoArgs      = 0;
        m_maxNoArgs      = 1;
        m_returnType     = "world::IObjectTemplate_ptrproxy";
        m_hasReturnValue = false;
        m_isDynamic      = false;                                    // +0xA1 = 0 in this TU
        m_argTypes[0]    = "world::IObjectTemplate_ptrproxy";
        m_argNeedsConversion[0] = (std::string(m_argTypes[0]) == "std::string") ? 0 : -1;
        ::dice::hfe::consoleBindingList(kToolObjectConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue.ptr = world::objectTemplateManager->getActiveObjectTemplate();
        }
        else if (m_argCount == 1)
        {
            m_hasReturnValue = false;
            objectTemplateAdm.setActiveObjectTemplate(BF2_CC_ARG(world::IObjectTemplate_ptrproxy, 0).ptr);
        }
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        if (index == 1)
        {
            static world::IObjectTemplate_ptrproxy s;
            std::istringstream in(value);
            in >> s;
            m_args[0] = reinterpret_cast<std::string*>(&s);
        }
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    world::IObjectTemplate_ptrproxy m_returnValue;       // +0xA4
};
static ConsoleClass150 s_consoleClass150;
} // namespace

namespace {
void consoleObjectTemplateActiveSafe(const std::string& className, world::IObjectTemplate_ptrproxy tmpl)
{
    objectTemplateAdm.setActiveObjectTemplate(className, tmpl.ptr);
}
} // namespace
BF2_CONSOLE_METHOD_2(activeSafe, consoleObjectTemplateActiveSafe, std::string, world::IObjectTemplate_ptrproxy, kToolObjectConsoleTag)

// ELF ConsoleClass152, executor 0x08808A30: named or active template information.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(info, objectTemplateAdm.getObjectTemplateInfo, std::string, true,
                                         world::IObjectTemplate_ptrproxy,
                                         world::objectTemplateManager->getActiveObjectTemplate(), kToolObjectConsoleTag)

// ObjectTemplate.delete (ELF ConsoleClass153 at 0xac9030, executor 0xac2a00): removes the named or
// active template, destroying its objects first.
namespace {
class ConsoleClassObjectTemplateDelete : public ::dice::hfe::ConsoleObjectBaseImpl
{
public:
    ConsoleClassObjectTemplateDelete()
    {
        m_objectName     = ::dice::hfe::consoleDefaultName();
        m_access         = ::dice::hfe::consoleDefaultAccess();
        m_category       = ::dice::hfe::consoleDefaultCategory();
        m_functionName   = "delete";
        m_type           = 0;
        m_minNoArgs      = 0;
        m_maxNoArgs      = 1;
        m_returnType     = "void";
        m_hasReturnValue = false;
        m_isDynamic      = false;
        m_argTypes[0]    = "world::IObjectTemplate_ptrproxy";
        m_argNeedsConversion[0] = (std::string(m_argTypes[0]) == "std::string") ? 0 : -1;
        ::dice::hfe::consoleBindingList(kToolObjectConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        m_hasReturnValue = false;
        const world::IObjectTemplate* objectTemplate = (m_argCount == 1)
            ? BF2_CC_ARG(world::IObjectTemplate_ptrproxy, 0).ptr
            : world::objectTemplateManager->getActiveObjectTemplate();
        objectTemplateAdm.deleteTemplate(objectTemplate);
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        if (index == 1)
        {
            static world::IObjectTemplate_ptrproxy s;
            std::istringstream in(value);
            in >> s;
            m_args[0] = reinterpret_cast<std::string*>(&s);
        }
    }
    BF2_CC_NO_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
};
static ConsoleClassObjectTemplateDelete s_consoleClassObjectTemplateDelete;
} // namespace

// ELF ConsoleClass154/155, executors 0x08809200/0x088093D0: update one template or every template.
BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(update, objectTemplateAdm.updateTemplate, void, true,
                                             world::IObjectTemplate_ptrproxy,
                                             world::objectTemplateManager->getActiveObjectTemplate(), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(updateAll, objectTemplateAdm.updateAllTemplates, true, kToolObjectConsoleTag)
// ELF ConsoleClass156, executor 0x088099B0/gate 0x08809690; BF2.exe constructor 0x717AAC,
// executor 0x717B2A/gate 0x57E764: always active, optional prefix (empty when omitted).
// Both call ObjectTemplateAdm::listTemplates (ELF 0x0832ABA0, BF2.exe 0x732300).
// The sole ObjectTemplate.list registration belongs to ToolObject in both images:
// BF2.exe appends to 0xA0E9F8 via 0x7161B7; ModuleToolObject::init 0x716191 registers it.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(list, objectTemplateAdm.listTemplates, std::string, true,
                                        std::string, std::string(), kToolObjectConsoleTag)
// ObjectTemplate.printScript (ELF ConsoleClass157 at 0xac8a90 -> printTemplateCreationScript): the
// selected/named template's .con text. FH2 parses the setOnlyForHuman / setOnlyForAI flags out of
// this reply.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(printScript, objectTemplateAdm.printTemplateCreationScript,
                                         std::string, true, world::IObjectTemplate_ptrproxy,
                                         world::objectTemplateManager->getActiveObjectTemplate(),
                                         kToolObjectConsoleTag)

// ELF ConsoleClass158..160, executors 0x0880A460/0x0880A9B0/0x0880ADC0.
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(saveAll, consoleSaveAllTemplates, bool, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(save, consoleSaveTemplate, bool, true,
                                         world::IObjectTemplate_ptrproxy,
                                         world::objectTemplateManager->getActiveObjectTemplate(), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(loadAll, consoleLoadAllTemplates, bool, true, kToolObjectConsoleTag)

// ObjectTemplate.type (ELF ConsoleClass161 at 0xac8670): the selected/named template's registered
// class name ("Kit", "Soldier", ...).
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(type, objectTemplateAdm.getTemplateType, std::string, true,
                                         world::IObjectTemplate_ptrproxy,
                                         world::objectTemplateManager->getActiveObjectTemplate(),
                                         kToolObjectConsoleTag)

// ObjectTemplate.listObjectsOfTemplate (ELF ConsoleClass137 at 0xaca3a0, executor 0xaca2a0): the
// same object rows as the Object binding, keyed on the named or active template.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(listObjectsOfTemplate, objectTemplateAdm.listObjectsOfTemplate,
                                         std::string, true, world::IObjectTemplate_ptrproxy,
                                         world::objectTemplateManager->getActiveObjectTemplate(),
                                         kToolObjectConsoleTag)

BF2_CONSOLE_OBJECT("Editor", 2, 0)
// ELF ConsoleClass169, executor 0x0880BA10: required destination, Boolean result.
BF2_CONSOLE_METHOD_1_RET_STATIC_ACTIVE(saveAllUsedTemplates, objectTemplateAdm.saveAllUsedTemplates,
                                       bool, true, std::string, kToolObjectConsoleTag)
// ELF ConsoleClass171/172, executors 0x0880BC10/0x0880BFE0. Deletion advertises string but returns none.
BF2_CONSOLE_METHOD_0_DISCARD_STATIC_ACTIVE(deleteAllObjects, objectTemplateAdm.deleteAllObjects,
                                          std::string, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(listObjects, objectTemplateAdm.listObjects,
                                       std::string, true, kToolObjectConsoleTag)
// BF2.exe 0x718382/0x71845A: file-static Editor commands return borrowed pointer proxies.
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(getActiveObjectTemplate, consoleGetActiveObjectTemplate,
                                       world::IObjectTemplate_ptrproxy, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(getActiveObject, consoleGetActiveObject,
                                       world::IObject_ptrproxy, true, kToolObjectConsoleTag)
// ELF ConsoleClass176/177/178, executors 0x0880CA60/0x0880CFE0/0x0880D3D0.
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(saveAllTemplates, consoleSaveAllTemplates, bool, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(saveAllObjects, consoleSaveAllObjects, bool, true, std::string,
                                        ObjectTemplateAdm::mDefaultSaveObjectFile, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(saveAllSpawners, objectTemplateAdm.saveAllSpawners,
                                       bool, true, kToolObjectConsoleTag)
// ELF ConsoleClass179/180, executors 0x0880DAF0/0x0880DE70: three required flags or default manifests.
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(saveSpawners, objectTemplateAdm.saveSpawners, true,
                                   bool, bool, bool, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(saveAllTemplatesAndObjects, consoleSaveAllTemplatesAndObjects,
                                       bool, true, kToolObjectConsoleTag)
// ELF ConsoleClass181/182, executors 0x0880E400/0x0880E8A0: level/Objects.con and object/ObjectTemplates.con.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(loadAllObjects, consoleLoadAllObjects, bool, true, std::string,
                                        std::string("Objects.con"), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(loadAllTemplatesAndObjects, consoleLoadAllTemplatesAndObjects,
                                       bool, true, kToolObjectConsoleTag)
// ELF ConsoleClass183/185/186, executors 0x0880EDB0/0x0880EFA0/0x0880F580.
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(listAllVehicles, objectTemplateAdm.listAllVehicles,
                                       std::string, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(updateAllTemplates, objectTemplateAdm.updateAllTemplates, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(listTemplates, objectTemplateAdm.listTemplates, std::string, true,
                                        std::string, std::string(), kToolObjectConsoleTag)
// ELF ConsoleClass187/188, executors 0x0880FA10/0x0880FDC0: proxy metadata, discarded results.
BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(setActiveObject, objectTemplateAdm.setActiveObject,
                                             world::IObject_ptrproxy, true, world::IObject_ptrproxy,
                                             world::objectManager->getActiveObject(), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(setActiveObjectTemplate, objectTemplateAdm.setActiveObjectTemplate,
                                             world::IObjectTemplate_ptrproxy, true, world::IObjectTemplate_ptrproxy,
                                             world::objectTemplateManager->getActiveObjectTemplate(), kToolObjectConsoleTag)
// ELF ConsoleClass190/191/192, executors 0x08810170/0x08810520/0x088108D0.
BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(deleteTemplate, objectTemplateAdm.deleteTemplate, void, true,
                                             world::IObjectTemplate_ptrproxy,
                                             world::objectTemplateManager->getActiveObjectTemplate(), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(updateTemplate, objectTemplateAdm.updateTemplate, void, true,
                                             world::IObjectTemplate_ptrproxy,
                                             world::objectTemplateManager->getActiveObjectTemplate(), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(deleteObject, objectTemplateAdm.deleteObject, void, true,
                                             world::IObject_ptrproxy,
                                             world::objectManager->getActiveObject(), kToolObjectConsoleTag)
// ELF ConsoleClass193/194/195, executors 0x08810EB0/0x08811500/0x08811B60: creation scripts and instance rows.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(printTemplateCreationScript, objectTemplateAdm.printTemplateCreationScript,
                                         std::string, true, world::IObjectTemplate_ptrproxy,
                                         world::objectTemplateManager->getActiveObjectTemplate(), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(printObjectCreationScript, objectTemplateAdm.printObjectCreationScript,
                                         std::string, true, world::IObject_ptrproxy,
                                         world::objectManager->getActiveObject(), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE(listObjectsOfTemplate, objectTemplateAdm.listObjectsOfTemplate,
                                         std::string, true, world::IObjectTemplate_ptrproxy,
                                         world::objectTemplateManager->getActiveObjectTemplate(), kToolObjectConsoleTag)
// ELF ConsoleClass196/197, executors 0x08811F80/0x08812330.
BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(start, objectTemplateAdm.start, void, true, world::IObject_ptrproxy,
                                             world::objectManager->getActiveObject(), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE(stop, objectTemplateAdm.stop, void, true, world::IObject_ptrproxy,
                                             world::objectManager->getActiveObject(), kToolObjectConsoleTag)
// ELF ConsoleClass199/200, executors 0x088126E0/0x08812890: explicit template versus active cursor.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(quickReloadTemplate, consoleQuickReloadTemplate, true,
                                   world::IObjectTemplate_ptrproxy, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(quickReloadActiveTemplate, consoleQuickReloadActiveTemplate, true, kToolObjectConsoleTag)
// ELF ConsoleClass201/202, executors 0x08812E60/0x08813080: saveTemplateToFile discards its Boolean result.
BF2_CONSOLE_METHOD_2_DISCARD_STATIC_ACTIVE(saveTemplateToFile, objectTemplateAdm.saveTemplateToFile,
                                          bool, true, std::string, std::string, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(saveAllEffects, objectTemplateAdm.saveAllEffects, true, kToolObjectConsoleTag)
// ELF ConsoleClass203, executor 0x08813990: integer archive status.
BF2_CONSOLE_METHOD_3_RET_ACTIVE(saveFolderToArchive, consoleSaveFolderToArchive, int, true,
                                std::string, bool, bool, kToolObjectConsoleTag)

// ELF 0x08813F20 accesses administrator +1, also read by saveAllObjects 0x0832EE50.
// ELF 0x08818470 reads +0; its setter invokes setShowEntryPoints and discards the result.
struct ObjectTemplateAdmConsoleAccess
{
    static bool saveVehicles() { return objectTemplateAdm.m_flag1; }
    static void saveVehicles(bool value) { objectTemplateAdm.m_flag1 = value; }
    static bool showEntryPoints() { return objectTemplateAdm.m_flag0; }
};
// ELF ConsoleClass204, executor 0x08813F20: static Boolean property.
BF2_CONSOLE_PROPERTY_STATIC(saveVehicles, bool, ObjectTemplateAdmConsoleAccess::saveVehicles(),
                             ObjectTemplateAdmConsoleAccess::saveVehicles, kToolObjectConsoleTag)
// ELF ConsoleClass206, executor 0x088146D0: two strings and an integer result.
BF2_CONSOLE_METHOD_2_RET(saveTemplateTreeStructure, consoleSaveTemplateTreeStructure, int,
                         std::string, std::string, kToolObjectConsoleTag)
// ELF ConsoleClass211/212, executors 0x08814B40/0x08814F60: renderer manager text listings.
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(listMeshes, objectTemplateAdm.listMeshes, std::string, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(listTextures, objectTemplateAdm.listTextures, std::string, true, kToolObjectConsoleTag)
// ELF ConsoleClass214..217, executors 0x08815150/0x08815520/0x088158B0/0x08815C80.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(deleteAllLayers, objectTemplateAdm.deleteAllLayers, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(getActiveLayer, consoleGetActiveLayer, std::string, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(getActiveLayerId, consoleGetActiveLayerId, int, true, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(listLayers, objectTemplateAdm.listLayers, std::string, true, kToolObjectConsoleTag)
// ELF ConsoleClass219/220, executors 0x08816080/0x08816460: omission selects main or ID 0.
BF2_CONSOLE_METHOD_0_1_STATIC_VALUE(setActiveLayer, objectTemplateAdm.setActiveLayer, true,
                                    std::string, std::string(DefaultLayer), kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_STATIC_VALUE(setActiveLayerId, objectTemplateAdm.setActiveLayerId, true, int, 0, kToolObjectConsoleTag)
// ELF ConsoleClass221..224, executors 0x08816830/0x08816C50/0x08817070/0x088176A0.
BF2_CONSOLE_METHOD_0_1_STATIC_VALUE(removeLayer, objectTemplateAdm.removeLayer, true,
                                    std::string, ObjectTemplateAdm::mActiveLayer, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_STATIC_VALUE(hideLayer, objectTemplateAdm.hideLayer, true,
                                    std::string, ObjectTemplateAdm::mActiveLayer, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_0_1_STATIC_VALUE(showLayer, objectTemplateAdm.showLayer, true,
                                    std::string, ObjectTemplateAdm::mActiveLayer, kToolObjectConsoleTag)
BF2_CONSOLE_METHOD_1_2_STATIC_ACTIVE(renameLayer, consoleRenameLayer, true,
                                     std::string, std::string, kToolObjectConsoleTag)
// ELF ConsoleClass225, executor 0x08817B30: create and select a layer.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(createNewLayer, objectTemplateAdm.createNewLayer, true, std::string, kToolObjectConsoleTag)
// ELF ConsoleClass226, executor 0x08817F20: the second registration invokes the same operation.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(createNewLayer, objectTemplateAdm.createNewLayer, true, std::string, kToolObjectConsoleTag)
// ELF ConsoleClass227, executor 0x08818470: query byte +0, set through the administrator method.
BF2_CONSOLE_PROPERTY_STATIC(ShowEntryPoints, bool, ObjectTemplateAdmConsoleAccess::showEntryPoints(),
                             objectTemplateAdm.setShowEntryPoints, kToolObjectConsoleTag)

// Handed to the console registry by tool::ModuleToolObject::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& toolObjectConsoleObjects()
{
    return consoleBindingList(kToolObjectConsoleTag);
}

} // namespace tool
} // namespace hfe
} // namespace dice
