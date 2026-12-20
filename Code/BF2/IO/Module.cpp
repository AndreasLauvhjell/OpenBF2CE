// One translation unit owns this original console list; registration follows ELF instance addresses.
// Console bindings for file and settings operations. [CHOSEN] Source placement.
#include "../Core/ConsoleObjectMacro.h"
#include "File/FileManager.h"
#include "SettingsManager.h"
#include "Console/Console.h"              // io::mainConsole - console.allowMultipleFileLoad's receiver
#include "../Core/SettingsRepostitory.h"
#include "../Core/EventManager.h"
#include "../Core/Types.h"
#include "../Core/StringUtil.h"           // compareIgnoreCase - the Console reflection rows
#include <cstdio>                           // sprintf - Console_getEnumName
#include <string>

namespace dice {
namespace hfe {
namespace io {

namespace {

// Stands in for the original's file-scope list. ModuleIO::init registers it.
const char* const kFileConsoleTag = "io.FileManager";

// Stores a registered string setting and posts its change event only when the value differs.
// BF2VoipServer.dll 0x10010E92
// BF2VoipServer.exe 0x00419FE3
// BF2.exe 0x0069431A.
bool consoleSettingsStringSet(std::string& name, const std::string& value)
{
    if (settingsManager->m_registeredVars.find(name) == settingsManager->m_registeredVars.end())
        return false;
    const bool changed = settings->stringGet(name, std::string("UnSet")) != value;
    settings->stringSet(name, value);
    if (changed && eventManager)
        eventManager->postEvent(EventCategory(5), 1, &name, 0.0f);
    return true;
}

// Mounts the named archive at mountPath, defaulting contentCheck to true. The console binding discards the result.
void consoleMountArchive(const std::string& archiveName, const std::string& mountPath,
                         bool contentCheck = true)
{
    fileManager->mountArchive(archiveName, mountPath, contentCheck);
}

} // namespace

// Console registry-reflection bindings. They read mainConsoleObjects and return strings.
// getActiveMethods lists active rows for an object or component prefix; isSetGet reports properties.
// Preserve argument counts/types and register this Console block before the other console families.
// Bindings that require activeMethodConsole remain unpublished until its dispatch-time assignment
// exists; publishing those executors against the current null pointer would fault.

// The helpers (external linkage in retail: _ZN4dice3hfe2io...Console_<name>...)
namespace {

// [CHOSEN] Returns the part of name before its first dot, or the whole name when no dot exists.
// BF2VoipServer.dll 0x1000D328
// BF2VoipServer.exe 0x00416671
std::string consoleNameBeforeDot(const std::string& name)
{
    std::string part(name);
    const std::string::size_type dot = part.find(".");
    if (dot != std::string::npos)
        part = part.substr(0, dot);
    return part;
}

// The member part: everything after the first '.', or "" (dedicated 0x640DDF, BF2.exe 0x68EFED).
// [CHOSEN] name.
// BF2VoipServer.dll 0x1000D38D
// BF2VoipServer.exe 0x004166D6
std::string consoleNameAfterDot(const std::string& name)
{
    std::string part;
    const std::string::size_type dot = name.find(".");
    if (dot != std::string::npos)
        part = name.substr(dot + 1, name.length() - dot - 1);
    return part;
}

const char* const kConsoleInvalidName  = "ERROR: Objectname or/and functionname are invalide";
// hasRange and getCategory spell it without the final 'e' - in all three images.
const char* const kConsoleInvalidName2 = "ERROR: Objectname or/and functionname are invalid";

} // namespace

// getMaxNoArgs (+0x2C) argument types, space-separated (getArgType +0x24). A negative count still
// prints argType 0: the shipped test is `count != 0`, not `count > 0`.
// BF2VoipServer.dll 0x1000D3F9
// BF2VoipServer.exe 0x00416742
std::string Console_getArgumentTypes(const std::string& objectName, const std::string& methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    const int count = object->getMaxNoArgs();
    if (count)
    {
        result.append(object->getArgType(0));
        for (int i = 1; i < count; ++i)
        {
            result.append(" ");
            result.append(object->getArgType(i));
        }
    }
    return result;
}

// Returns an enum value's display name by temporarily setting the console property and restoring its text value.
// The query invokes the property and may therefore trigger setter side effects.
// BF2VoipServer.dll 0x1000DBEC
// BF2VoipServer.exe 0x00416E64
std::string Console_getEnumName(const std::string& objectName, const std::string& methodName, int value)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    std::string args[1];
    const std::string original = object->execute(args, 0);
    std::string previous("");                       // a dead copy of the saved value, as shipped
    previous = original;
    char buffer[112];                               // ELF 112 B; both PEs reserve 100
    std::sprintf(buffer, "%d", value);
    args[0] = buffer;
    object->execute(args, 1);
    result = object->execute(args, 0);
    args[0] = original;
    object->execute(args, 1);
    return result;
}

// getRangeAsString (+0x3C): "<min> <max>" - " " for a row with no range.
// BF2VoipServer.dll 0x1000D4AA
// BF2VoipServer.exe 0x004167F3
std::string Console_getRange(const std::string& objectName, const std::string& methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    const std::pair<std::string, std::string> range = object->getRangeAsString();
    result.append(range.first);
    result.append(" ");
    result.append(range.second);
    return result;
}

// getDeltaAsString (+0x40).
// BF2VoipServer.dll 0x1000D543
// BF2VoipServer.exe 0x0041688C
std::string Console_getDelta(const std::string& objectName, const std::string& methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    result = object->getDeltaAsString();
    return result;
}

// hasBundledType (+0x50): "1" / "0".
// BF2VoipServer.dll 0x1000D5B5
// BF2VoipServer.exe 0x004168FE
std::string Console_hasBundledType(const std::string& objectName, const std::string& methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    result.append(object->hasBundledType() ? "1" : "0");
    return result;
}

// getTypeDescription (+0x54).
// BF2VoipServer.dll 0x1000D629
// BF2VoipServer.exe 0x00416972
std::string Console_getTypeDescription(const std::string& objectName, const std::string& methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    result = object->getTypeDescription();
    return result;
}

// getReturnType (+0x20).
// BF2VoipServer.dll 0x1000D69B
// BF2VoipServer.exe 0x004169E4
std::string Console_getReturnType(const std::string& objectName, const std::string& methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    result.append(object->getReturnType());
    return result;
}

// isDynamic (+0x48): "1" / "0". This helper and the next three take the member name by value
// (mangled `...ERKSsSs`).
// BF2VoipServer.dll 0x1000D6FD
// BF2VoipServer.exe 0x00416A46
std::string Console_isDynamic(const std::string& objectName, std::string methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    result.append(object->isDynamic() ? "1" : "0");
    return result;
}

// isSetGet (+0x4C): "1" for a set/get property (type 1), "0" otherwise.
// BF2VoipServer.dll 0x1000D77B
// BF2VoipServer.exe 0x00416AC4
std::string Console_isSetGet(const std::string& objectName, std::string methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName);
    result.append(object->isSetGet() ? "1" : "0");
    return result;
}

// hasRange (+0x34): "1" / "0".
// BF2VoipServer.dll 0x1000D7F9
// BF2VoipServer.exe 0x00416B42
std::string Console_hasRange(const std::string& objectName, std::string methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName2);
    result.append(object->hasRange() ? "1" : "0");
    return result;
}

// getCategory (+0x1C, an unsigned char): the name of the binding's defaults-block category. This
// table is what names the category ids the generated blocks carry (ObjectTemplate (2, 11) = Flags,
// (2, 18) = Light, (2, 24) = WindAffector, ...).
// BF2VoipServer.dll 0x1000D877
// BF2VoipServer.exe 0x00416BC0
std::string Console_getCategory(const std::string& objectName, std::string methodName)
{
    std::string result;
    ConsoleObject* object = mainConsoleObjects->getConsoleObject(objectName, methodName);
    if (!object)
        return std::string(kConsoleInvalidName2);
    switch (object->getCategory())
    {
    case 0:  result.append("Default"); break;
    case 1:  result.append("Physics"); break;
    case 2:  result.append("Damage"); break;
    case 3:  result.append("ResourceTree"); break;
    case 4:  result.append("SourceControl"); break;
    case 5:  result.append("Movement"); break;
    case 6:  result.append("Output"); break;
    case 7:  result.append("Rotation"); break;
    case 8:  result.append("Camera"); break;
    case 9:  result.append("Hud"); break;
    case 10: result.append("Ammo"); break;
    case 11: result.append("Flags"); break;
    case 12: result.append("Environment"); break;
    case 13: result.append("EditorEngineSettings"); break;
    case 14: result.append("AI"); break;
    case 15: result.append("PlayerControlObject"); break;
    case 16: result.append("FireArm"); break;
    case 17: result.append("Sound"); break;
    case 18: result.append("Light"); break;
    case 19: result.append("Particle"); break;
    case 20: result.append("Projectile"); break;
    case 21: result.append("Emitter"); break;
    case 22: result.append("Rendering"); break;
    case 23: result.append("Animation"); break;
    case 24: result.append("WindAffector"); break;
    case 25: result.append("EffectBundleSettings"); break;
    case 26: result.append("AlphaIntensity"); break;
    case 27: result.append("EmitFrequency"); break;
    case 28: result.append("EmitSpeed"); break;
    case 29: result.append("StartAge"); break;
    case 30: result.append("SoundIntensity"); break;
    case 31: result.append("AgeScale"); break;
    case 32: result.append("LodSettings"); break;
    default: result.append("Undefined"); break;
    }
    return result;
}

// Every registered row whose object name matches the text before the first '.' (case-insensitive)
// and whose isActive() holds - so for ObjectTemplate, only the rows that accept the current template -
// one function name per line, in registration order. With "Object.member" the list keeps only the
// rows whose own name, cut at its first '.', equals <member> (case-insensitive): "ObjectTemplate.armor"
// yields the armor.* rows.
// BF2VoipServer.dll 0x1000DD42
// BF2VoipServer.exe 0x00416FBA
std::string Console_getActiveMethods(const std::string& name)
{
    const std::string objectName = consoleNameBeforeDot(name);
    const std::string memberFilter = consoleNameAfterDot(name);
    std::string result;
    const ConsoleObjects::ConsoleObjectList& objects = mainConsoleObjects->getConsoleObjects();
    for (ConsoleObjects::ConsoleObjectList::const_iterator it = objects.begin(); it != objects.end(); ++it)
    {
        ConsoleObject* object = *it;
        if (!object->isActive())                                                        // +0x30
            continue;
        if (compareIgnoreCase(object->getObjectName(), objectName.c_str()) != 0)        // +0x0C
            continue;
        if (!memberFilter.empty())
        {
            const std::string member = consoleNameBeforeDot(std::string(object->getFunctionName()));
            if (compareIgnoreCase(memberFilter.c_str(), member.c_str()) != 0)
                continue;
        }
        result.append(object->getFunctionName());                                       // +0x10, re-read
        result.append("\n");
    }
    return result;
}

// Console state, scripts and registry reflection.

// BF2.exe 0x6914F3, 0x691F00, 0x69200F, 0x693C28..0x693F34. These
// file-static properties dispatch to mainConsole, without a singleton null guard.
#define CONSOLE_STATE(name, T, setter, getter) \
namespace { \
class BF2_CC_NAME : public ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(name, 1, 0, 1, #T, false) \
        m_argTypes[0] = #T; \
    BF2_CC_TAIL(1, kFileConsoleTag) \
    bool isObjectActive() const { return true; } \
    void executeObjectMethod() { \
        if (m_argCount == 0) { m_hasReturnValue = true; m_returnValue = mainConsole->getter(); } \
        else if (m_argCount == 1) { const T argument = BF2_CC_ARG(T, 0); m_hasReturnValue = false; mainConsole->setter(argument); } \
    } \
    void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(T, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
    T m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

namespace {
std::string consoleListVariables(const std::string& prefix) { return mainConsole->listVariables(prefix); }
std::string consoleListConstants(const std::string& prefix) { return mainConsole->listConstants(prefix); }
bool consoleBindKey(int key, const std::string& script) { return mainConsole->bindKeyToConsoleScript(key, script); }
}
// BF2.exe 0x69211E/0x6922C7 default the prefix to v_/c_; 0x692470 binds key and script.
#define CONSOLE_LIST(name, target, prefix) \
namespace { \
class BF2_CC_NAME : public ConsoleObjectBaseImpl { \
    BF2_CC_HEAD(name, 0, 0, 1, "std::string", false) \
        m_argTypes[0] = "std::string"; \
    BF2_CC_TAIL(1, kFileConsoleTag) \
    bool isObjectActive() const { return true; } \
    void executeObjectMethod() { \
        if (m_argCount == 0) { m_hasReturnValue = true; m_returnValue = target(prefix); } \
        else if (m_argCount == 1) { const std::string argument = BF2_CC_ARG(std::string, 0); m_hasReturnValue = true; m_returnValue = target(argument); } \
    } \
    void setArgFromString(int index, const std::string& value) { BF2_CC_CONVERT(std::string, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
    std::string m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// The returning two-argument generator is dynamic; this retail row is file-static.
namespace {
class ConsoleBindKey : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x1000EF0E
    ConsoleBindKey()
    {
        m_objectName = consoleDefaultName(); m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory(); m_functionName = "bindKeyToConsoleScript";
        m_type = 0; m_minNoArgs = m_maxNoArgs = 2; m_returnType = "bool";
        m_hasReturnValue = false; m_isDynamic = false;
        m_argTypes[0] = "int"; m_argTypes[1] = "std::string";
        m_argNeedsConversion[0] = -1; m_argNeedsConversion[1] = 0;
        consoleBindingList(kFileConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return true; }
    // BF2VoipServer.dll 0x1000EF9F
    void executeObjectMethod()
    {
        if (m_argCount != 2) return;
        // ELF 0x0850F9C0; BF2.exe 0x00692501; dedicated PE 0x00644E98.
        const int key = BF2_CC_ARG(int, 0);
        const std::string script = BF2_CC_ARG(std::string, 1);
        m_hasReturnValue = true;
        m_returnValue = consoleBindKey(key, script);
    }
    // BF2VoipServer.dll 0x1000EFF2
    void setArgFromString(int index, const std::string& value)
    { BF2_CC_CONVERT(int, 1) BF2_CC_CONVERT(std::string, 2) }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    bool m_returnValue;
};

// BF2.exe 0x691655/0x691744: one to five strings; omitted arguments are empty.
// The bool returned by run is assigned as one character; script output is discarded.
class ConsoleRun : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x1000E0F3
    ConsoleRun()
    {
        m_objectName = consoleDefaultName(); m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory(); m_functionName = "run";
        m_type = 0; m_minNoArgs = 1; m_maxNoArgs = 5; m_returnType = "std::string";
        m_hasReturnValue = false; m_isDynamic = false;
        for (int i = 0; i < 5; ++i) { m_argTypes[i] = "std::string"; m_argNeedsConversion[i] = 0; }
        consoleBindingList(kFileConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return true; }
    // BF2VoipServer.dll 0x1000E1E2 (row identity only).
    void executeObjectMethod()
    {
        if (m_argCount < 1 || m_argCount > 5) return;
        std::string args[5];
        for (int i = 0; i < m_argCount; ++i) args[i] = BF2_CC_ARG(std::string, i);
        m_hasReturnValue = true;
        // ELF 0x0850D006..0x0850D042: signed AL, replace(begin,end,1,char).
        // BF2.exe 0x0069181A..0x00691820 calls string::operator=(char).
        m_returnValue.assign(1,static_cast<char>(mainConsole->run(
            args[0],args[1],args[2],args[3],args[4],"","","","",Console::ignoredString_)));
    }
    // BF2VoipServer.dll 0x1000E7A9
    void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(std::string, 1) BF2_CC_CONVERT(std::string, 2)
        BF2_CC_CONVERT(std::string, 3) BF2_CC_CONVERT(std::string, 4) BF2_CC_CONVERT(std::string, 5)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    std::string m_returnValue;
};
}

// Shared two-string reflection binding. Explicit class-name suffixes avoid collisions with line-generated names.
#define BF2_IO_CONSOLE_REFLECTION_ROW_2(ClassName, fnLiteral, target)                              \
namespace {                                                                                        \
class ClassName : public ConsoleObjectBaseImpl                                                     \
{                                                                                                  \
public:                                                                                            \
    ClassName()                                                                                    \
    {                                                                                              \
        m_objectName     = consoleDefaultName();                                                   \
        m_access         = consoleDefaultAccess();                                                 \
        m_category       = consoleDefaultCategory();                                               \
        m_functionName   = (fnLiteral);                                                            \
        m_type           = 0;                                                                      \
        m_minNoArgs      = 2;                                                                      \
        m_maxNoArgs      = 2;                                                                      \
        m_returnType     = "std::string";                                                          \
        m_hasReturnValue = false;                                                                  \
        m_isDynamic      = false;                                                                  \
        m_argTypes[0]    = "std::string";                                                          \
        m_argTypes[1]    = "std::string";                                                          \
        for (int i = 0; i < 2; ++i)                                                                \
            m_argNeedsConversion[i] = (std::string(m_argTypes[i]) == "std::string") ? 0 : -1;     \
        consoleBindingList(kFileConsoleTag).push_back(this);                                       \
    }                                                                                              \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 2) return;                                                               \
        std::string objectName = BF2_CC_ARG(std::string, 0);                                       \
        std::string methodName = BF2_CC_ARG(std::string, 1);                                       \
        m_hasReturnValue = true;                                                                   \
        m_returnValue = target(objectName, methodName);                                            \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(std::string, 1)                                                             \
        BF2_CC_CONVERT(std::string, 2)                                                             \
    }                                                                                              \
    BF2_CC_RETURN_AS_STRING                                                                        \
    BF2_CC_COMMON_HOOKS                                                                            \
private:                                                                                           \
    std::string m_returnValue;                                     /* +0xA4 */                     \
};                                                                                                 \
static ClassName s_##ClassName;                                                                    \
}

// Console.getEnumName <object> <member> <int> - ConsoleClass444: argc exactly 3, the third argument
// converted as an int (setArgFromString index 3, ELF 0x8510510) and read before hasReturnValue is set.
namespace {
class ConsoleClass444_getEnumName : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x1000F278
    ConsoleClass444_getEnumName()
    {
        m_objectName     = consoleDefaultName();
        m_access         = consoleDefaultAccess();
        m_category       = consoleDefaultCategory();
        m_functionName   = "getEnumName";
        m_type           = 0;
        m_minNoArgs      = 3;
        m_maxNoArgs      = 3;
        m_returnType     = "std::string";
        m_hasReturnValue = false;
        m_isDynamic      = false;
        m_argTypes[0]    = "std::string";
        m_argTypes[1]    = "std::string";
        m_argTypes[2]    = "int";
        for (int i = 0; i < 3; ++i)
            m_argNeedsConversion[i] = (std::string(m_argTypes[i]) == "std::string") ? 0 : -1;
        consoleBindingList(kFileConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    // BF2VoipServer.dll 0x1000F32F
    virtual void executeObjectMethod()
    {
        if (m_argCount != 3) return;
        std::string objectName = BF2_CC_ARG(std::string, 0);
        std::string methodName = BF2_CC_ARG(std::string, 1);
        const int value = BF2_CC_ARG(int, 2);
        m_hasReturnValue = true;
        m_returnValue = Console_getEnumName(objectName, methodName, value);
    }
    // BF2VoipServer.dll 0x1000F401
    virtual void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(std::string, 2)
        BF2_CC_CONVERT(int, 3)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    std::string m_returnValue;                                     // +0xA4
};
} // namespace

// Console.getActiveMethods <object>[.<member>] - ConsoleClass454: argc exactly 1.
namespace {
class ConsoleClass454_getActiveMethods : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x100105FA
    ConsoleClass454_getActiveMethods()
    {
        m_objectName     = consoleDefaultName();
        m_access         = consoleDefaultAccess();
        m_category       = consoleDefaultCategory();
        m_functionName   = "getActiveMethods";
        m_type           = 0;
        m_minNoArgs      = 1;
        m_maxNoArgs      = 1;
        m_returnType     = "std::string";
        m_hasReturnValue = false;
        m_isDynamic      = false;
        m_argTypes[0]    = "std::string";
        m_argNeedsConversion[0] = (std::string(m_argTypes[0]) == "std::string") ? 0 : -1;
        consoleBindingList(kFileConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    // BF2VoipServer.dll 0x100106EA
    virtual void executeObjectMethod()
    {
        if (m_argCount != 1) return;
        std::string name = BF2_CC_ARG(std::string, 0);
        m_hasReturnValue = true;
        m_returnValue = Console_getActiveMethods(name);
    }
    // BF2VoipServer.dll 0x10010675
    virtual void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(std::string, 1)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    std::string m_returnValue;                                     // +0xA4
};
} // namespace

// console.allowMultipleFileLoad - dedicated PE defaults 0x770C50 ("Console", 2, 0); ctor 0x646B37
// (vtable off_7F17F8, property bool, m_isDynamic = 0). isObjectActive 0x70FC1B is unconditionally
// true; executor 0x646BF6 dispatches IConsole +124/+128 (set/get, OldConsole fields at +0x120). The
// receiver is the main console singleton; like the shipped executor it is not null-checked.
namespace {
class ConsoleClass_allowMultipleFileLoad : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x10010BBB
    ConsoleClass_allowMultipleFileLoad()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "allowMultipleFileLoad";
        m_type = 1;
        m_minNoArgs = 0;
        m_maxNoArgs = 1;
        m_returnType = "bool";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argTypes[0] = "bool";
        m_argNeedsConversion[0] = -1;
        consoleBindingList(kFileConsoleTag).push_back(this);
    }
    bool isObjectActive() const override { return true; }
    // BF2VoipServer.dll 0x10010C79
    void executeObjectMethod() override
    {
        if (m_argCount == 1)
        {
            m_hasReturnValue = false;
            mainConsole->setAllowMultipleFileLoad(BF2_CC_ARG(bool, 0));
        }
        else if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue = mainConsole->getAllowMultipleFileLoad();
        }
    }
    // BF2VoipServer.dll 0x10010C2C
    void setArgFromString(int index, const std::string& value) override { BF2_CC_CONVERT(bool, 1) }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    bool m_returnValue;
};
} // namespace

// Binding defaults are set independently for each console object.

namespace {
class ConsoleClass503 : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x10010CCD
    ConsoleClass503()
    {
        m_objectName = "SettingsManager";
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "stringSet";
        m_type = 0;
        m_minNoArgs = m_maxNoArgs = 2;
        m_returnType = "bool";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argTypes[0] = "std::string";
        m_argTypes[1] = "std::string";
        m_argNeedsConversion[0] = m_argNeedsConversion[1] = 0;
        consoleBindingList(kFileConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    // BF2VoipServer.dll 0x10010E2E
    virtual void executeObjectMethod()
    {
        if (m_argCount != 2) return;
        std::string name = BF2_CC_ARG(std::string, 0);
        std::string value = BF2_CC_ARG(std::string, 1);
        m_hasReturnValue = true;
        m_returnValue = consoleSettingsStringSet(name, value);
    }
    // BF2VoipServer.dll 0x10010D59
    virtual void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(std::string, 2)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    bool m_returnValue;
};
}

#if DEDICATED
// SettingsManager.boolSet / SettingsManager.floatGet - dedicated PE defaults 0x770E66
// ("SettingsManager", access 1, category 0); ctors 0x646FB9 / 0x647DFC (vtable off_7F1930 /
// off_7F1D20, both file-static, m_isDynamic = 0). isObjectActive 0x70FC1B is unconditionally true.
// boolSet takes (std::string, bool) and returns bool; floatGet takes std::string and returns float.
// Both first require the name to be a registered variable and otherwise answer false / -1.0
// (PE helpers 0x64715B / 0x647F5D), then delegate to settings->boolGet/boolSet and settings->floatGet.
namespace {
// BF2VoipServer.dll 0x1001113D
// BF2VoipServer.exe 0x0041A28E
bool consoleSettingsBoolSet(std::string& name, bool value)
{
    if (settingsManager->m_registeredVars.find(name) == settingsManager->m_registeredVars.end())
        return false;
    const bool changed = settings->boolGet(name, false) != value;
    settings->boolSet(name, value);
    if (changed && eventManager)
        eventManager->postEvent(EventCategory(5), 1, &name, 0.0f);
    return true;
}

// BF2VoipServer.dll 0x10011E28
// BF2VoipServer.exe 0x0041AF98
float consoleSettingsFloatGet(const std::string& name)
{
    if (settingsManager->m_registeredVars.find(name) == settingsManager->m_registeredVars.end())
        return -1.0f;
    return settings->floatGet(name, -1.0f);
}
} // namespace

namespace {
class ConsoleClass_boolSet : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x10010FAC
    ConsoleClass_boolSet()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "boolSet";
        m_type = 0;
        m_minNoArgs = 2;
        m_maxNoArgs = 2;
        m_returnType = "bool";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argTypes[0] = "std::string";
        m_argTypes[1] = "bool";
        m_argNeedsConversion[0] = 0;
        m_argNeedsConversion[1] = -1;
        consoleBindingList(kFileConsoleTag).push_back(this);
    }
    bool isObjectActive() const override { return true; }
    // BF2VoipServer.dll 0x100110E6
    void executeObjectMethod() override
    {
        if (m_argCount != 2) return;
        std::string name = BF2_CC_ARG(std::string, 0);
        const bool value = BF2_CC_ARG(bool, 1);
        m_hasReturnValue = true;
        m_returnValue = consoleSettingsBoolSet(name, value);
    }
    // BF2VoipServer.dll 0x10011039
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(bool, 2)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    bool m_returnValue;
};

class ConsoleClass_floatGet : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x10011CF7
    ConsoleClass_floatGet()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "floatGet";
        m_type = 0;
        m_minNoArgs = 1;
        m_maxNoArgs = 1;
        m_returnType = "float";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argTypes[0] = "std::string";
        m_argNeedsConversion[0] = 0;
        consoleBindingList(kFileConsoleTag).push_back(this);
    }
    bool isObjectActive() const override { return true; }
    // BF2VoipServer.dll 0x10011DDD
    void executeObjectMethod() override
    {
        if (m_argCount != 1) return;
        std::string name = BF2_CC_ARG(std::string, 0);
        m_hasReturnValue = true;
        m_returnValue = consoleSettingsFloatGet(name);
    }
    // BF2VoipServer.dll 0x10011D68
    void setArgFromString(int index, const std::string& value) override { BF2_CC_CONVERT(std::string, 1) }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    float m_returnValue;
};
} // namespace
#endif

#if !DEDICATED
// BF2.exe 0x006948ED. The receiver owns the registry; the repository is global.
bool SettingsManagerBase::floatSet(std::string& name, const float& value)
{
    if (m_registeredVars.find(name) == m_registeredVars.end()) return false;
    const bool changed = settings->floatGet(name, -1.0f) != value;
    settings->floatSet(name, value);
    if (changed && eventManager)
        eventManager->postEvent(EventCategory(5), 1, &name, 0.0f);
    return true;
}

// BF2.exe 0x00694B0C.
bool SettingsManagerBase::U32Set(std::string& name, const unsigned int& value)
{
    if (m_registeredVars.find(name) == m_registeredVars.end()) return false;
    const bool changed = settings->U32Get(name, 0u) != value;
    settings->U32Set(name, value);
    if (changed && eventManager)
        eventManager->postEvent(EventCategory(5), 1, &name, 0.0f);
    return true;
}

// BF2.exe 0x00694E72.
bool SettingsManagerBase::boolGet(const std::string& name)
{
    if (m_registeredVars.find(name) == m_registeredVars.end()) return false;
    return settings->boolGet(name, false);
}
// BF2.exe 0x00694FE8.
int SettingsManagerBase::intGet(const std::string& name)
{
    if (m_registeredVars.find(name) == m_registeredVars.end()) return -1;
    return settings->intGet(name, -1);
}
// BF2.exe 0x0069515E.
float SettingsManagerBase::floatGet(const std::string& name)
{
    if (m_registeredVars.find(name) == m_registeredVars.end()) return -1.0f;
    return settings->floatGet(name, -1.0f);
}
// BF2.exe 0x006952DA.
unsigned int SettingsManagerBase::U32Get(const std::string& name)
{
    if (m_registeredVars.find(name) == m_registeredVars.end()) return 0;
    return settings->U32Get(name, 0u);
}

// BF2.exe 0x006946DD: this+90 registry, unconditional store, notification only on change.
bool SettingsManagerBase::intSet(std::string& name, const int& value)
{
    if (m_registeredVars.find(name) == m_registeredVars.end()) return false;
    const bool changed = settings->intGet(name, -1) != value;
    settings->intSet(name, value);
    if (changed && eventManager)
        eventManager->postEvent(EventCategory(5), 1, &name, 0.0f);
    return true;
}

// BF2.exe 0x00694CD6: this+90 registry, result by value, UnSet fallback.
std::string SettingsManagerBase::stringGet(const std::string& name)
{
    if (m_registeredVars.find(name) == m_registeredVars.end()) return std::string("UnSet");
    return settings->stringGet(name, std::string("UnSet"));
}

#endif
namespace {
template<class T>
bool consoleSettingsSet(std::string& name, const T& value, const T& fallback,
                        const T& (SettingsRepostitory::*get)(const std::string&, const T&),
                        void (SettingsRepostitory::*set)(const std::string&, const T&))
{
    if (settingsManager->m_registeredVars.find(name) == settingsManager->m_registeredVars.end())
        return false;
    const bool changed = (settings->*get)(name, fallback) != value;
    (settings->*set)(name, value);
    if (changed && eventManager)
        eventManager->postEvent(EventCategory(5), 1, &name, 0.0f);
    return true;
}

#if DEDICATED
template<class T>
T consoleSettingsGet(const std::string& name, const T& fallback,
                     const T& (SettingsRepostitory::*get)(const std::string&, const T&))
{
    if (settingsManager->m_registeredVars.find(name) == settingsManager->m_registeredVars.end())
        return fallback;
    return (settings->*get)(name, fallback);
}
#endif

// These fixed-arity methods return values, unlike the void-command generator macros.
#define SETTINGS_SET_BINDING(method, T, call) \
class Settings_##method : public ConsoleObjectBaseImpl { \
public: \
    Settings_##method() { \
        m_objectName = "SettingsManager"; m_functionName = #method; \
        m_access = 1; m_category = 0; m_type = 0; m_minNoArgs = m_maxNoArgs = 2; \
        m_returnType = "bool"; m_hasReturnValue = false; m_isDynamic = false; \
        m_argTypes[0] = "std::string"; m_argTypes[1] = #T; \
        m_argNeedsConversion[0] = 0; m_argNeedsConversion[1] = -1; \
        consoleBindingList(kFileConsoleTag).push_back(this); \
    } \
    bool isObjectActive() const override { return true; } \
    void executeObjectMethod() override { \
        if (m_argCount != 2) return; \
        std::string name = BF2_CC_ARG(std::string, 0); \
        const T value = BF2_CC_ARG(T, 1); \
        m_hasReturnValue = true; \
        m_returnValue = call; \
    } \
    void setArgFromString(int index, const std::string& value) override { \
        BF2_CC_CONVERT(std::string, 1) BF2_CC_CONVERT(T, 2) \
    } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: bool m_returnValue; \
}; \
static Settings_##method s_settings_##method;

#define SETTINGS_GET_BINDING(method, T, call) \
class Settings_##method : public ConsoleObjectBaseImpl { \
public: \
    Settings_##method() { \
        m_objectName = "SettingsManager"; m_functionName = #method; \
        m_access = 1; m_category = 0; m_type = 0; m_minNoArgs = m_maxNoArgs = 1; \
        m_returnType = #T; m_hasReturnValue = false; m_isDynamic = false; \
        m_argTypes[0] = "std::string"; m_argNeedsConversion[0] = 0; \
        consoleBindingList(kFileConsoleTag).push_back(this); \
    } \
    bool isObjectActive() const override { return true; } \
    void executeObjectMethod() override { \
        if (m_argCount != 1) return; \
        const std::string name = BF2_CC_ARG(std::string, 0); \
        m_hasReturnValue = true; \
        m_returnValue = call; \
    } \
    void setArgFromString(int index, const std::string& value) override { \
        BF2_CC_CONVERT(std::string, 1) \
    } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: T m_returnValue; \
}; \
static Settings_##method s_settings_##method;

} // namespace

namespace {
void consoleAddPath(const std::string& path) { fileManager->addPath(path); }
bool consoleDeleteFile(const std::string& path) { return fileManager->deleteFile(path); }
bool consoleMoveFile(const std::string& from, const std::string& to) { return fileManager->moveFile(from, to); }
bool consoleCopyFile(const std::string& from, const std::string& to) { return fileManager->copyFile(from, to, true); }
}

// fileManager.fileExists - dedicated PE defaults 0x771186 ("FileManager", access 2, category 0);
// ctor 0x64AC82 (vtable off_7F2D70, method, m_isDynamic = 1). isObjectActive 0x64B16F is
// `fileManager != 0`; executor 0x64ACF6 dispatches IFileManager +0x1C (FileManager::fileExists).
namespace {
bool consoleFileExists(const std::string& name) { return fileManager->fileExists(name); }
} // namespace

// Returns the file-manager command list registered by ModuleIO.
// unmountArchive is available only through C++, with no console binding.
ConsoleObjectList& fileManagerConsoleObjects()
{
    return consoleBindingList(kFileConsoleTag);
}

} // namespace io
} // namespace hfe
} // namespace dice

// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace io {

namespace {  }

namespace {  }

namespace {  }

namespace {  }

namespace {  }

namespace {  }
#if DEDICATED
namespace {  }
#endif
#if !DEDICATED
namespace {  }
#endif

#if DEDICATED
namespace {

}
#endif
#if !DEDICATED
namespace {  }
#endif


} } } // namespace dice::hfe::io

// IO/Module.cpp: original FILE basename attested; directory [INFERRED].
// Console bindings for the active control map and its manager.
// The console checks object activity before invoking executors; executors require a live target.
// ELF 0x08503A90 registers the complete input binding list in the dedicated image.
// Preserve command spelling, omitted-argument defaults and the declared overload order.
// [PLATFORM] manager names are passed by value in PE and by const reference in ELF;
// these typed bindings use the ELF declarations.

#include "../Core/BuildConfig.h"

#include "../Core/ConsoleObjectMacro.h"
#include "Input/Input.h"

#include <string>

namespace dice {
namespace hfe {
namespace io {

extern IBase* controlMapManager;                       // Core/Globals.cpp; PE ds:0x9FFCB4
extern IBase* inputDeviceManager;                      // Core/Globals.cpp; PE ds:0x9FFCB0

namespace {

const char* const kControlMapConsoleTag = "io.FileManager";

// The two accessors the executors reach the engine through. Neither guards anything - see above.
IControlMapManager* manager()
{
    return static_cast<IControlMapManager*>(static_cast<void*>(controlMapManager));
}
// BF2VoipServer.dll 0x1000DAAF
// BF2VoipServer.exe 0x00416DF8
// ELF 0x084FF650.
// BF2.exe 0x0068F80F; dedicated PE 0x0064169D.
IControlMap* getActiveControlMap()                               // 0x68F80F: `controlMapManager->[+0x34]()`
{
    return manager()->getActive();
}

// Sets an input device's axis scale. Returns false when the device is unavailable.
// The returned device must support the advanced input interface.
// ELF 0x084FF670.
IInputDevice* getInputDevice(InputDeviceFlags device)
{
    return inputDeviceManager
        ? static_cast<IInputDeviceManager*>(static_cast<void*>(inputDeviceManager))->getInputDevice(device)
        : 0;
}

// BF2VoipServer.dll 0x1000DAF2
// BF2VoipServer.exe 0x00416E3B
// ELF 0x084FF6F0.
bool inputDevice_setAxisScale(InputDeviceFlags device, InputDeviceAxes axis, float scale)
{
    IInputDevice* dev = getInputDevice(device);
    if (!dev)
        return false;
    static_cast<IAdvancedInputDevice*>(dev)->setAxisScale(axis, scale);
    return true;
}

// BF2.exe 0x68F82D: unavailable devices return false; advanced devices receive the axis and flag.
// BF2VoipServer.dll 0x1000DACD
// BF2VoipServer.exe 0x00416E16
// ELF 0x084FF6A0.
bool inputDevice_setInvertAxis(InputDeviceFlags device, InputDeviceAxes axis, bool invert)
{
    IInputDevice* dev = getInputDevice(device);
    if (!dev)
        return false;
    static_cast<IAdvancedInputDevice*>(dev)->setInvertAxis(axis, invert);
    return true;
}

// The three manager rows (guard 0x695810)
void consoleCreate(const std::string& name)           { manager()->create(name); }            // +0x14
void consoleSetActive(const std::string& name)        { manager()->setActive(name); }         // +0x30 (MSVC: the string overload)
void consoleDeleteControlMap(const std::string& name) { manager()->deleteControlMap(name); }  // +0x28 (MSVC: the string overload)

// The map rows with a fixed arity (guard 0x695E0C)
void consoleDump()                                    { getActiveControlMap()->dump(true); }            // +0xB4, literal 1
void consoleSetButtonRiseTime(float t)                { getActiveControlMap()->setButtonRiseTime(t); }  // +0x5C
void consoleSetButtonFallTime(float t)                { getActiveControlMap()->setButtonFallTime(t); }  // +0x60
void consoleSetDoubleTapTime(float t)                 { getActiveControlMap()->setDoubleTapTime(t); }   // +0x64
void consoleSetAxisScale(InputDeviceAxes axis, float scale) { getActiveControlMap()->setAxisScale(axis, scale); } // +0x98
void consoleSetYawFactor(float f)                     { getActiveControlMap()->setYawFactor(f); }       // +0xA0
void consoleSetPitchFactor(float f)                   { getActiveControlMap()->setPitchFactor(f); }     // +0xA4

// The three properties: get on argc 0 (hasReturnValue true), set on argc 1
bool  consoleGetInvertMouse()                         { return getActiveControlMap()->getInvertMouse(); }          // +0x84
void  consoleSetInvertMouse(bool invert)              { getActiveControlMap()->setInvertMouse(invert); }           // +0x80
float consoleGetMouseSensitivity()                    { return getActiveControlMap()->getMouseSensitivity(); }     // +0x8C
void  consoleSetMouseSensitivity(float s)             { getActiveControlMap()->setMouseSensitivity(s); }           // +0x88
float consoleGetKeyboardSensitivity()                 { return getActiveControlMap()->getKeyboardSensitivity(); }  // +0x94
void  consoleSetKeyboardSensitivity(float s)          { getActiveControlMap()->setKeyboardSensitivity(s); }        // +0x90

// The eight mapping rows. Each names the ELF-order overload its MSVC slot resolves to.
// 0x695F47 -> +0x3C = addAxisMapping(int, Flags, Axes, bool, bool)                 [ELF +0x2C]
void consoleAddAxisToAxisMapping(int axisId, InputDeviceFlags device, InputDeviceAxes axis, bool a, bool b)
{ getActiveControlMap()->addAxisMapping(axisId, device, axis, a, b); }
// Maps the first button to positive input and the second to negative input.
void consoleAddButtonsToAxisMapping(int axisId, InputDeviceFlags device, InputDeviceButtons positive, InputDeviceButtons negative, bool a)
{ getActiveControlMap()->addAxisMapping(axisId, device, positive, negative, a); }
// Maps the first key to positive input and the second to negative input.
void consoleAddKeysToAxisMapping(int axisId, InputDeviceFlags device, InputDeviceKeys positive, InputDeviceKeys negative, bool a)
{ getActiveControlMap()->addAxisMapping(axisId, device, positive, negative, a); }
// Each mixed-device mapping parses its fourth token as device flags (ELF 0x851EB70/0x851F610;
// BF2.exe constructors 0x696273/0x696591 store InputDeviceFlags in argument slot four).
void consoleAddKeyAndButtonToAxisMapping(int axisId, InputDeviceFlags device, InputDeviceKeys key, InputDeviceFlags device2, InputDeviceButtons button, bool a)
{ getActiveControlMap()->addAxisMapping(axisId, device, key, device2, button, a); }
void consoleAddButtonAndKeyToAxisMapping(int axisId, InputDeviceFlags device, InputDeviceButtons button, InputDeviceFlags device2, InputDeviceKeys key, bool a)
{ getActiveControlMap()->addAxisMapping(axisId, device, button, device2, key, a); }
// 0x696D8C -> +0x4C = addTriggerMapping(int, Flags, Buttons, float, bool)          [ELF +0x44]
void consoleAddButtonToTriggerMapping(int triggerId, InputDeviceFlags device, InputDeviceButtons button, float f, bool b)
{ getActiveControlMap()->addTriggerMapping(triggerId, device, button, f, b); }
// 0x697036 -> +0x48 = addTriggerMapping(int, Flags, Keys, float, bool)             [ELF +0x48]
void consoleAddKeyToTriggerMapping(int triggerId, InputDeviceFlags device, InputDeviceKeys key, float f, bool b)
{ getActiveControlMap()->addTriggerMapping(triggerId, device, key, f, b); }
// 0x6975EF -> +0x44 = addTriggerMapping(int, int, Flags, Axes, bool, float, float) [ELF +0x4C]
// Both executor arms push two `fldz` for the last two floats; only the bool is ever parsed.
void consoleAddAxisToTriggerMapping(int triggerId, int secondaryId, InputDeviceFlags device, InputDeviceAxes axis, bool b)
{ getActiveControlMap()->addTriggerMapping(triggerId, secondaryId, device, axis, b, 0.0f, 0.0f); }

} // namespace

// `InputDevices` - SetConsoleClassDefaults 0x770F56 ("InputDevices", access 1, category 0). The
// device-axis-scale command (PE ctor 0x64831F, argc 3, return bool) lives on this object, not on
// ControlMap; it is registered in both images.

// BF2.exe ctor 0x69531E, executor 0x69548D; file-static, bool result, exactly three arguments.
namespace {
class ConsoleSetInvertAxis : public ConsoleObjectBaseImpl
{
public:
    // BF2VoipServer.dll 0x10012041
    ConsoleSetInvertAxis()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess(); m_category = consoleDefaultCategory();
        m_functionName = "setInvertAxis"; m_type = 0;
        m_minNoArgs = m_maxNoArgs = 3; m_returnType = "bool";
        m_hasReturnValue = false; m_isDynamic = false;
        m_argTypes[0] = "InputDeviceFlags";
        m_argTypes[1] = "InputDeviceAxes";
        m_argTypes[2] = "bool";
        for (int i = 0; i < 3; ++i) m_argNeedsConversion[i] = -1;
        consoleBindingList(kControlMapConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return true; }
    // BF2VoipServer.dll 0x100121B0
    void executeObjectMethod()
    {
        if (m_argCount != 3) return;
        m_hasReturnValue = true;
        m_returnValue = inputDevice_setInvertAxis(BF2_CC_ARG(InputDeviceFlags, 0),
            BF2_CC_ARG(InputDeviceAxes, 1), BF2_CC_ARG(bool, 2));
    }
    // BF2VoipServer.dll 0x100120F1
    void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(InputDeviceFlags, 1)
        BF2_CC_CONVERT(InputDeviceAxes, 2)
        BF2_CC_CONVERT(bool, 3)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
    bool m_returnValue;
};
}


// Handed to the console registry by ModuleIO::init (Core/ModuleRegistry.cpp), beside the
// FileManager list from the same retail translation unit.
ConsoleObjectList& controlMapConsoleObjects()
{
    return consoleBindingList(kControlMapConsoleTag);
}

} // namespace io
} // namespace hfe
} // namespace dice


// Static declarations retain the original list order in every image.
namespace dice { namespace hfe { namespace io {
BF2_CONSOLE_OBJECT("Console", 2, 0)
// ELF 0x0850C240; BF2.exe 0x00691570; dedicated PE 0x00643E47: own input before dispatch.
CONSOLE_STATE(workingPath, std::string, setWorkingPath, getWorkingPath)
namespace { ConsoleRun s_consoleRun; }
CONSOLE_STATE(echo, bool, setEcho, getEcho)
CONSOLE_STATE(echoErrors, bool, setEchoErrors, getEchoErrors)
// ELF 0x0850ECB0/0x0850F2C0; BF2.exe 0x0069219C/0x00692345;
// dedicated PE 0x00644B11/0x00644CCB: capture a supplied prefix before publishing a result.
CONSOLE_LIST(listVariables, consoleListVariables, "v_")
CONSOLE_LIST(listConstants, consoleListConstants, "c_")
namespace { ConsoleBindKey s_consoleBindKey; }
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass443_getArgumentTypes, "getArgumentTypes", Console_getArgumentTypes)
namespace { ConsoleClass444_getEnumName s_consoleClass444; }
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass445_getRange,           "getRange",           Console_getRange)
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass446_getReturnType,      "getReturnType",      Console_getReturnType)
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass447_getDelta,           "getDelta",           Console_getDelta)
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass448_hasBundledType,     "hasBundledType",     Console_hasBundledType)
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass449_getTypeDescription, "getTypeDescription", Console_getTypeDescription)
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass450_isDynamic,          "isDynamic",          Console_isDynamic)
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass451_isSetGet,           "isSetGet",           Console_isSetGet)
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass452_hasRange,           "hasRange",           Console_hasRange)
BF2_IO_CONSOLE_REFLECTION_ROW_2(ConsoleClass453_getCategory,        "getCategory",        Console_getCategory)
namespace { ConsoleClass454_getActiveMethods s_consoleClass454; }
CONSOLE_STATE(maxLineSize, int, setMaxLineSize, getMaxLineSize)
CONSOLE_STATE(maxHistorySize, int, setMaxHistorySize, getMaxHistorySize)
CONSOLE_STATE(maxCommandHistorySize, int, setMaxCommandHistorySize, getMaxCommandHistorySize)
CONSOLE_STATE(useRelativePaths, bool, setUseRelativePaths, getUseRelativePaths)
namespace { ConsoleClass_allowMultipleFileLoad s_consoleAllowMultipleFileLoad; }
BF2_CONSOLE_OBJECT("SettingsManager", 1, 0)
namespace { ConsoleClass503 s_settingsStringSet; }
#if DEDICATED
namespace { ConsoleClass_boolSet s_settingsBoolSet; }
#endif
// These commands are also registered in the dedicated images:
// ELF 0x08518070..0x0851AA40; client 0x00694686..0x0069528F;
// dedicated 0x00647334..0x006480AE. The two handwritten dedicated rows above
// already provide boolSet and floatGet.
#if !DEDICATED
namespace {
SETTINGS_SET_BINDING(boolSet, bool, consoleSettingsSet<bool>(name, value, false,
    &SettingsRepostitory::boolGet, &SettingsRepostitory::boolSet))
}
#endif
#if DEDICATED
SETTINGS_SET_BINDING(intSet, int, consoleSettingsSet<int>(name, value, -1,
    &SettingsRepostitory::intGet, &SettingsRepostitory::intSet))
SETTINGS_SET_BINDING(floatSet, float, consoleSettingsSet<float>(name, value, -1.0f,
    &SettingsRepostitory::floatGet, &SettingsRepostitory::floatSet))
SETTINGS_SET_BINDING(U32Set, U32, consoleSettingsSet<U32>(name, value, 0u,
    &SettingsRepostitory::U32Get, &SettingsRepostitory::U32Set))
SETTINGS_GET_BINDING(stringGet, std::string, consoleSettingsGet<std::string>(name, std::string("UnSet"),
    &SettingsRepostitory::stringGet))
SETTINGS_GET_BINDING(boolGet, bool, consoleSettingsGet<bool>(name, false, &SettingsRepostitory::boolGet))
SETTINGS_GET_BINDING(intGet, int, consoleSettingsGet<int>(name, -1, &SettingsRepostitory::intGet))
#else
SETTINGS_SET_BINDING(intSet, int, settingsManager->intSet(name, value))
SETTINGS_SET_BINDING(floatSet, float, settingsManager->floatSet(name, value))
SETTINGS_SET_BINDING(U32Set, U32, settingsManager->U32Set(name, value))
SETTINGS_GET_BINDING(stringGet, std::string, settingsManager->stringGet(name))
SETTINGS_GET_BINDING(boolGet, bool, settingsManager->boolGet(name))
SETTINGS_GET_BINDING(intGet, int, settingsManager->intGet(name))
#endif
// ELF instance 0x08ACA4C0 (ConsoleClass512) follows intGet.
#if DEDICATED
namespace { ConsoleClass_floatGet s_settingsFloatGet; }
#endif
#if !DEDICATED
namespace {
SETTINGS_GET_BINDING(floatGet, float, settingsManager->floatGet(name))
}
#endif
#if DEDICATED
SETTINGS_GET_BINDING(U32Get, U32, consoleSettingsGet<U32>(name, 0u, &SettingsRepostitory::U32Get))
#else
SETTINGS_GET_BINDING(U32Get, U32, settingsManager->U32Get(name))
#endif
BF2_CONSOLE_OBJECT("InputDevices", 1, 0)
namespace { static ConsoleSetInvertAxis s_consoleSetInvertAxis; }
BF2_CONSOLE_METHOD_3_RET_ACTIVE(setAxisScale, inputDevice_setAxisScale, bool, true,
                                InputDeviceFlags, InputDeviceAxes, float, kControlMapConsoleTag)
BF2_CONSOLE_OBJECT("ControlMap", 1, 0)
// ctor 0x69567A, exec 0x6956EB; ELF instance 0x08ACA7C0 follows InputDevices.
BF2_CONSOLE_METHOD_1_ACTIVE(create, consoleCreate, controlMapManager != 0,
                            std::string, kControlMapConsoleTag)
// ctor 0x69579F, exec 0x69581C.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setActive, consoleSetActive, controlMapManager != 0,
                            std::string, kControlMapConsoleTag)
// ctor 0x6958D0, exec 0x695941.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(deleteControlMap, consoleDeleteControlMap, controlMapManager != 0,
                            std::string, kControlMapConsoleTag)
// ctor 0x6959F5, exec 0x695A47. argc exactly 0; the executor passes a literal 1 to dump(bool).
BF2_CONSOLE_METHOD_0_ACTIVE(dump, consoleDump, getActiveControlMap() != 0, kControlMapConsoleTag)
// ctor 0x695A68, exec 0x695B26.
BF2_CONSOLE_METHOD_1_ACTIVE(setButtonRiseTime, consoleSetButtonRiseTime, getActiveControlMap() != 0,
                            float, kControlMapConsoleTag)
// ctor 0x695B4B, exec 0x695C09.
BF2_CONSOLE_METHOD_1_ACTIVE(setButtonFallTime, consoleSetButtonFallTime, getActiveControlMap() != 0,
                            float, kControlMapConsoleTag)
// ctor 0x695C2E, exec 0x695CEC.
BF2_CONSOLE_METHOD_1_ACTIVE(setDoubleTapTime, consoleSetDoubleTapTime, getActiveControlMap() != 0,
                            float, kControlMapConsoleTag)
// ctor 0x695D11, exec 0x695F47. argTypes {int, InputDeviceFlags, InputDeviceAxes, bool, bool}.
BF2_CONSOLE_METHOD_4_5_ACTIVE(addAxisToAxisMapping, consoleAddAxisToAxisMapping, getActiveControlMap() != 0,
                              int, InputDeviceFlags, InputDeviceAxes, bool, bool, false,
                              kControlMapConsoleTag)
// ctor 0x695FC8, exec 0x6961F2. {int, InputDeviceFlags, InputDeviceButtons, InputDeviceButtons, bool}.
BF2_CONSOLE_METHOD_4_5_ACTIVE(addButtonsToAxisMapping, consoleAddButtonsToAxisMapping, getActiveControlMap() != 0,
                              int, InputDeviceFlags, InputDeviceButtons, InputDeviceButtons, bool, false,
                              kControlMapConsoleTag)
// ctor 0x696273, exec 0x6964F9. {int, InputDeviceFlags, InputDeviceKeys, InputDeviceFlags, InputDeviceButtons, bool}.
BF2_CONSOLE_METHOD_5_6_ACTIVE(addKeyAndButtonToAxisMapping, consoleAddKeyAndButtonToAxisMapping, getActiveControlMap() != 0,
                              int, InputDeviceFlags, InputDeviceKeys, InputDeviceFlags, InputDeviceButtons, bool, false,
                              kControlMapConsoleTag)
// ctor 0x696591, exec 0x696817. {int, InputDeviceFlags, InputDeviceButtons, InputDeviceFlags, InputDeviceKeys, bool}.
BF2_CONSOLE_METHOD_5_6_ACTIVE(addButtonAndKeyToAxisMapping, consoleAddButtonAndKeyToAxisMapping, getActiveControlMap() != 0,
                              int, InputDeviceFlags, InputDeviceButtons, InputDeviceFlags, InputDeviceKeys, bool, false,
                              kControlMapConsoleTag)
// ctor 0x6968AF, exec 0x696AD9. {int, InputDeviceFlags, InputDeviceKeys, InputDeviceKeys, bool}.
BF2_CONSOLE_METHOD_4_5_ACTIVE(addKeysToAxisMapping, consoleAddKeysToAxisMapping, getActiveControlMap() != 0,
                              int, InputDeviceFlags, InputDeviceKeys, InputDeviceKeys, bool, false,
                              kControlMapConsoleTag)
// ctor 0x696B5A, exec 0x696D8C. {int, InputDeviceFlags, InputDeviceButtons, float, bool}.
BF2_CONSOLE_METHOD_4_5_ACTIVE(addButtonToTriggerMapping, consoleAddButtonToTriggerMapping, getActiveControlMap() != 0,
                              int, InputDeviceFlags, InputDeviceButtons, float, bool, false,
                              kControlMapConsoleTag)
// Preserve the command's capital A; lookup is case-insensitive.
BF2_CONSOLE_METHOD_4_5_ACTIVE(AddKeyToTriggerMapping, consoleAddKeyToTriggerMapping, getActiveControlMap() != 0,
                              int, InputDeviceFlags, InputDeviceKeys, float, bool, false,
                              kControlMapConsoleTag)
// ctor 0x6971F6, exec 0x6972B4.
// ELF instance 0x08ACB240 follows AddKeyToTriggerMapping (0x08ACB180).
BF2_CONSOLE_METHOD_2_ACTIVE(setAxisScale, consoleSetAxisScale, getActiveControlMap() != 0,
                            io::InputDeviceAxes, float, kControlMapConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(setYawFactor, consoleSetYawFactor, getActiveControlMap() != 0,
                            float, kControlMapConsoleTag)
// ctor 0x6972DC, exec 0x69739A.
BF2_CONSOLE_METHOD_1_ACTIVE(setPitchFactor, consoleSetPitchFactor, getActiveControlMap() != 0,
                            float, kControlMapConsoleTag)
// ctor 0x6973C2, exec 0x6975EF. {int, int, InputDeviceFlags, InputDeviceAxes, bool}.
BF2_CONSOLE_METHOD_4_5_ACTIVE(addAxisToTriggerMapping, consoleAddAxisToTriggerMapping, getActiveControlMap() != 0,
                              int, int, InputDeviceFlags, InputDeviceAxes, bool, false,
                              kControlMapConsoleTag)
// ctor 0x69768A, exec 0x697748 - type 1, argc 0..1, returnType "bool". dice's capital I is kept.
BF2_CONSOLE_PROPERTY_FN(InvertMouse, bool, getActiveControlMap() != 0,
                        consoleGetInvertMouse(), consoleSetInvertMouse, kControlMapConsoleTag)
// ctor 0x6977A3, exec 0x697861 - type 1, argc 0..1, returnType "float".
BF2_CONSOLE_PROPERTY_FN(mouseSensitivity, float, getActiveControlMap() != 0,
                        consoleGetMouseSensitivity(), consoleSetMouseSensitivity, kControlMapConsoleTag)
// ctor 0x6978B5, exec 0x697973 - type 1, argc 0..1, returnType "float".
BF2_CONSOLE_PROPERTY_FN(keyboardSensitivity, float, getActiveControlMap() != 0,
                        consoleGetKeyboardSensitivity(), consoleSetKeyboardSensitivity, kControlMapConsoleTag)
BF2_CONSOLE_OBJECT("fileManager", 2, 0)
// BF2.exe 0x6979C7: file-static addPath. 0x697E91/0x697FC4/0x69818A:
// dynamic file operations, active only with fileManager; copyFile passes a literal true flag.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(addPath, consoleAddPath, fileManager != 0, std::string, kFileConsoleTag)
// ELF 0x8523EB0 / BF2.exe 0x697BA5: two owned strings, then an optional bool (default true).
BF2_CONSOLE_METHOD_2_3_VALUE_ACTIVE(mountArchive, consoleMountArchive, fileManager != 0, std::string, std::string, bool, kFileConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_RET_ACTIVE(fileExists, consoleFileExists, bool, fileManager != 0,
                                std::string, kFileConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_RET_ACTIVE(deleteFile, consoleDeleteFile, bool, fileManager != 0,
                                std::string, kFileConsoleTag)
BF2_CONSOLE_METHOD_2_VALUE_RET_ACTIVE(moveFile, consoleMoveFile, bool, fileManager != 0,
                                std::string, std::string, kFileConsoleTag)
BF2_CONSOLE_METHOD_2_VALUE_RET_ACTIVE(copyFile, consoleCopyFile, bool, fileManager != 0,
                                std::string, std::string, kFileConsoleTag)
} } } // namespace dice::hfe::io

BF2_CONSOLE_OBJECT("FileManager", 2, 0)
#undef CONSOLE_STATE
#undef CONSOLE_LIST
#undef BF2_IO_CONSOLE_REFLECTION_ROW_2
#undef SETTINGS_SET_BINDING
#undef SETTINGS_GET_BINDING
