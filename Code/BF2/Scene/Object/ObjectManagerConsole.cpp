// Object/ObjectTemplate console bindings split from ObjectManager; file placement is [CHOSEN].
// Commands act on the active object or template and are registered by world::Module.
// Unimplemented bindings remain [FRONTIER] where marked.
#include "../../Core/ConsoleObjectMacro.h"
#include "ObjectManager.h"                       // objectManager->getActiveObject() - the receiver
#include "ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "PlayerManager.h"                      // playerManager - Player.active's receiver
#include "../../Game/Objects/IPlayer.h"         // world::IPlayer - Player.active's argument/result
#include "WindManager.h"                        // world::windManager - WindManager.*'s receiver
#include "ObjectUtil.h"                         // Object.setIsDisabledRecursive - updateFlagsRecursive
#include "ObjectTemplateUtil.h"
#include "../../Game/Objects/ObjectLayoutAccess.h"   // Object.togglePause - the raw +0x14 template read
#include "../../Game/Objects/Fx/EffectBundle.h"      // Object.togglePause - EffectBundle::togglePause
#include "../../Game/Objects/Visual/LightSource.h"
#include "../../Core/Ids.h"                           // CID_EffectBundleTemplate
#include "../../Math/Mat4.h"                     // get/setRotationZXY - Object.rotation
#include "../../Math/Vec3.h"
#include <list>
#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace world {

namespace {

// Stands in for the original's file-scope list (ELF 0x8B1B944). world::Module::init registers it.
const char* const kObjectManagerConsoleTag = "world.objectManager";

// ELF 0x8B1B930: shared selector, written by each LocalActiveObject binding.
struct LocalActiveObject
{
    static unsigned int mFlag;
#if !DEDICATED
    // Receiver-free accessors; names [INFERRED] from their console callers.
    static unsigned char getLayer();
    static unsigned char getGroup();
#endif
};
unsigned int LocalActiveObject::mFlag;
#if !DEDICATED
// BF2.exe 0x00711F94; the caller711F49 zero-extends AL for the int property.
unsigned char LocalActiveObject::getLayer()
{
    IObject* object = objectManager->getActiveObject();
    return object ? object->getLayer() : 0;
}
// BF2.exe 0x007121CE; same null behavior and byte return, group virtual slot.
unsigned char LocalActiveObject::getGroup()
{
    IObject* object = objectManager->getActiveObject();
    return object ? object->getGroup() : 0;
}
#endif
bool objectFlagActive(unsigned int mask)
{
    LocalActiveObject::mFlag = mask;
    return objectManager->getActiveObject() != 0;
}
bool objectFlagGet(unsigned int mask)
{
    LocalActiveObject::mFlag = mask;
    objectManager->getActiveObject();
    IObject* object = objectManager->getActiveObject();
    return (object->getFlags() & LocalActiveObject::mFlag) != 0;
}
template<unsigned int Mask> void objectFlagSet(bool value)
{
    LocalActiveObject::mFlag = Mask;
    objectManager->getActiveObject();
    IObject* object = objectManager->getActiveObject();
    if (value)
        object->updateFlags(LocalActiveObject::mFlag, 0);
    else
        object->updateFlags(0, LocalActiveObject::mFlag);
}
template<unsigned int Mask> void objectFlagRecursiveSet(bool value)
{
    LocalActiveObject::mFlag = Mask;
    objectManager->getActiveObject();
#if !DEDICATED || defined(_WIN32)
    // [PLATFORM] PE helpers BF2.exe 0x007122AB / dedicated 0x006CC160
    // capture the clear mask before the second query. ELF 0x087F0830
    // reloads it afterwards; both set arms reload after the query.
    const unsigned int clearMask = value ? 0u : LocalActiveObject::mFlag;
#endif
    IObject* object = objectManager->getActiveObject();
    if (value)
        updateFlagsRecursive(object, LocalActiveObject::mFlag, 0);
    else
#if !DEDICATED || defined(_WIN32)
        updateFlagsRecursive(object, 0, clearMask);
#else
        updateFlagsRecursive(object, 0, LocalActiveObject::mFlag);
#endif
}
void consoleObjectInitGrid(Vec2 min, Vec2 max, int cells, Vec3 offset)
{ objectManager->initGrid(min, max, cells, offset); }

// ELF 0x8B1B938: the two-word selector is shared by both player flag properties.
struct LocalActivePlayer
{
    static Flag32Bits<IPlayer> mFlag;
#if !DEDICATED
    static bool getFlags();
#endif
};
Flag32Bits<IPlayer> LocalActivePlayer::mFlag;
#if !DEDICATED
// BF2.exe 0x0071515B; the receiver register is discarded. Name [INFERRED].
// IPlayer's PE +0x28 is testFlags (ELF +0x2C), not setFlags.
bool LocalActivePlayer::getFlags()
{
    return playerManager->getActivePlayer()->testFlags(mFlag);
}
#endif
bool playerFlagActive(const Flag32Bits<IPlayer>& flag)
{
    LocalActivePlayer::mFlag = flag;
    return playerManager->getActivePlayer() != 0;
}
bool playerFlagGet(const Flag32Bits<IPlayer>& flag)
{
    LocalActivePlayer::mFlag = flag;
    playerManager->getActivePlayer();
#if !DEDICATED
    return LocalActivePlayer::getFlags();
#else
    return playerManager->getActivePlayer()->testFlags(LocalActivePlayer::mFlag);
#endif
}
void playerFlagSet(const Flag32Bits<IPlayer>& flag, bool value)
{
    LocalActivePlayer::mFlag = flag;
    playerManager->getActivePlayer();
    if (value)
        playerManager->getActivePlayer()->setFlags(LocalActivePlayer::mFlag);
    else
    {
        Flag32Bits<IPlayer> inverted;
        inverted.set = LocalActivePlayer::mFlag.clear;
        inverted.clear = LocalActivePlayer::mFlag.set;
        playerManager->getActivePlayer()->setFlags(inverted);
    }
}
// ELF PFIsAi/PFIsNetwork at 0x8AB0A28/30 are already registered by IPlayer.cpp.
void playerIsAiSet(bool value) { playerFlagSet(g_playerFlagBit0, value); }
void playerIsNetworkSet(bool value) { playerFlagSet(g_playerFlagBit1, value); }
// ELF 0x87DB1E0; BF2.exe 0x70FFCF: registry order, one trailing newline per name.
std::string playerManager_list()
{
    std::string result;
    const std::list<IPlayer*>& players = playerManager->getPlayers();
    for (IPlayer* player : players)
    {
        result += player->getName();
        result += "\n";
    }
    return result;
}
bool consolePlayerSaveAll(const std::string& fileName)
{ return playerManager->saveAllPlayers(fileName); }
IObject_ptrproxy consolePlayerVehicleGet()
{ return IObject_ptrproxy(playerManager->getActivePlayer()->getVehicle()); }
void consolePlayerVehicleSet(IObject_ptrproxy value)
{ playerManager->getActivePlayer()->setVehicle(value.ptr, -1); }
bool consolePlayerSetVehicleWithInputId(IObject_ptrproxy value, int inputId)
{ return playerManager->getActivePlayer()->setVehicle(value.ptr, inputId); }

// BF2.exe 0x7156EC/0x7157A8: preserve manager order and the trailing newline per class.
// ELF 0x087DAF90, ModuleWorld.cpp (objectManager-keyed namespace); manager slot +0x18.
std::string objectTemplateManager_listTemplateClasses()
{
    std::list<std::pair<unsigned int, std::string> > classes;
    objectTemplateManager->getTemplateClasses(classes);
    std::string result;
    for (const auto& entry : classes) { result += entry.second; result += "\n"; }
    return result;
}
// ELF 0x087DB110, ModuleWorld.cpp; player-manager slot +0x6C, same append order.
std::string playerManager_listTemplateClasses()
{
    std::list<std::pair<unsigned int, std::string> > classes;
    playerManager->getPlayerClasses(classes);
    std::string result;
    for (const auto& entry : classes) { result += entry.second; result += "\n"; }
    return result;
}
// BF2.exe 0x007104D1
LightSource* activeSkyLight()
{
    IObject* object = objectManager->getActiveObject();
    return object && object->getClassID() == CID_LightSource ? static_cast<LightSource*>(object) : 0;
}
// ELF 0x87E3070..0x87E61F0 copy the argument before selecting the light receiver.
void objectDirectionSet(Vec3 value) { activeSkyLight()->setDirection(value); }
void objectScaleSet(Vec3 value) { activeSkyLight()->setScale(value); }
void objectAttenuationRange1Set(float value) { activeSkyLight()->setAttenuationRange1(value); }
void objectAttenuationRange2Set(float value) { activeSkyLight()->setAttenuationRange2(value); }
void objectColorSet(Vec3 value) { activeSkyLight()->setColor(value); }
void objectHDRIntensitySet(float value) { activeSkyLight()->setHDRIntensity(value); }
void objectConeAngle1Set(float value) { activeSkyLight()->setConeAngle1(value); }
void objectConeAngle2Set(float value) { activeSkyLight()->setConeAngle2(value); }
void objectFovSet(float value) { activeSkyLight()->setFov(value); }
void objectRotationSecondarySet(Vec3 value)
{ objectManager->getActiveObject()->setRotationSecondary(value); }
// BF2.exe LightSource table 0x9096E8 +0x1E4 -> 0x67D990; ELF 0x82B18D0.
void consoleSetAsSkyLight() { activeSkyLight()->setAsSkyLight(); }
int consoleGetLightSourceMask() { return objectManager->getActiveObject()->getLightSourceMask(); }

// The create target: ConsoleClass353's executor (0x87F1C20) calls the manager's string,string
// overload (+0x5C) and returns the template pointer - which createTemplate has already published
// and made the active cursor on every path (including the already-exists path, which re-activates
// the existing template, and the unknown-class path, which clears the cursor - a .con typo makes
// every following property line silently inert, exactly as shipped).
IObjectTemplate* consoleObjectTemplateCreate(const std::string& className, const std::string& name)
{
    return objectTemplateManager->createTemplate(className, name);   // +0x5C
}

} // namespace

// BF2.exe 0x713A2E/0x714D49: file-static class listings have no receiver-availability guard.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)

BF2_CONSOLE_OBJECT("Player", 2, 0)

// Registers ObjectTemplate creation under category 11 (Flags).
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 11)

// ELF 0x087F2620..0x087F5C20 use LocalActiveObjectTemplate::mFlag at 0x08B1B934.
// Both executor arms select twice; the second query supplies the receiver. BF2.exe
// 0x00713BF0/0x00713C0C and dedicated PE 0x006CE6F0 preserve that shared selector.
namespace {
struct LocalActiveObjectTemplate
{
    static unsigned int mFlag;
};
unsigned int LocalActiveObjectTemplate::mFlag;
template <unsigned int Bit>
bool objTemplFlagActive()
{
    LocalActiveObjectTemplate::mFlag = Bit;
    return objectTemplateManager->getActiveObjectTemplate() != 0;
}
} // namespace


// Boolean properties update the active template's flags; an unused retail scratch store is omitted.
// Retail duplicates active-template queries; this helper uses one.
// The create command's current category differs from retail (2,0); this block uses (2,11).
namespace {
template <unsigned int Bit>
void objTemplFlagSet(bool v)
{
    LocalActiveObjectTemplate::mFlag = Bit;
    objectTemplateManager->getActiveObjectTemplate();
    IObjectTemplate* t = objectTemplateManager->getActiveObjectTemplate();
    if (v)
        t->updateFlags(LocalActiveObjectTemplate::mFlag, 0);
    else
        t->updateFlags(0, LocalActiveObjectTemplate::mFlag);
}
template <unsigned int Bit>
bool objTemplFlagGet()
{
    LocalActiveObjectTemplate::mFlag = Bit;
    objectTemplateManager->getActiveObjectTemplate();
    IObjectTemplate* t = objectTemplateManager->getActiveObjectTemplate();
    const unsigned int flags = t->getFlags();
    return (flags & LocalActiveObjectTemplate::mFlag) != 0;
}
} // namespace


// Read/write bit 0x10 on the active template, excluding it from editor saveAll output.
namespace {
void objTemplIsNotSaveableSet(bool v)
{
    IObjectTemplate* t = objectTemplateManager->getActiveObjectTemplate();
    if (v)
        t->updateFlags(16, 0);
    else
        t->updateFlags(0, 16);
}
} // namespace


// Preserves the preCacheObject command's no-op behavior: setter ignores its argument
// and getter returns false. This command does not set template bit 0x40.
namespace {
void objTemplPreCacheObjectSet(bool)
{
    objectTemplateManager->getActiveObjectTemplate();     // fetched and discarded, as shipped
}
bool objTemplPreCacheObjectGet()
{
    objectTemplateManager->getActiveObjectTemplate();     // fetched and discarded, as shipped
    return false;
}
} // namespace


// Creates a template from exactly two strings: registered class name and template name.
// Returns the template pointer formatted as text.
// ELF defaults 0x087DE039.
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)


// the `Object` block - SetConsoleClassDefaults("Object", 2, 0) at 0x87E0AC7. Receiver: the active
// object. Only `layer` null-checks it (its executor tests getActiveObject() before the vcall);
// the others dereference the pointer isObjectActive already vouched for - as shipped.
// ELF ConsoleClass229, executor 0x87E2A10; BF2.exe constructor 0x710348.
BF2_CONSOLE_OBJECT("ObjectManager", 2, 0)

BF2_CONSOLE_OBJECT("Object", 2, 0)


// BF2.exe 0x710F7A/0x711AB7: only lights accept setAsSkyLight; all active objects expose the mask.
BF2_CONSOLE_OBJECT("Object", 2, 0)


// Zero-argument pause command active only for an exact EffectBundleTemplate object.
// Execution relies on availability checking and does not guard the receiver again.
namespace {
EffectBundle* activeEffectBundle()
{
    IObject* object = objectManager->getActiveObject();                                     // +0x90
    if (object && object_detail::LayoutAccess::objectTemplate(object)->getClassID() == CID_EffectBundleTemplate)
        return static_cast<EffectBundle*>(object);
    return 0;
}
void objectTogglePause()
{
    activeEffectBundle()->togglePause();
}
} // namespace


// BF2.exe 0x7110A1 / 0x71110B: read-only, dynamic pointer property of the active object.
namespace {
class ConsoleClassObjectTemplate : public ConsoleObjectBaseImpl
{
public:
    ConsoleClassObjectTemplate()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "template";
        m_type = 2;
        m_minNoArgs = m_maxNoArgs = 0;
        m_returnType = "const IObjectTemplate*";
        m_hasReturnValue = false;
        m_isDynamic = true;
    BF2_CC_TAIL(0, kObjectManagerConsoleTag)
    bool isObjectActive() const { return objectManager->getActiveObject() != 0; }
    void executeObjectMethod()
    {
        if (m_argCount != 0) return;
        m_hasReturnValue = true;
        m_returnValue = objectManager->getActiveObject()->getTemplate();
    }
    void setArgFromString(int, const std::string&) {}
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    const IObjectTemplate* m_returnValue;
};
}


// Object.setLightSourceMask <int> - ConsoleClass251 (exec 0x87E9970, 43 B): argc must be 1 ->
// getActiveObject()->setLightSourceMask(int) (+0x13C). isObjectActive 0x87E9680: the active test.
namespace {
void objectSetLightSourceMask(int mask)
{
    objectManager->getActiveObject()->setLightSourceMask(mask);
}
} // namespace


// Object.layer - ConsoleClass256 (exec 0x87EB460, 87 B): an INT property over the object's u8
// layer - SET: `if (active) active->setLayer((u8)v)` (+0x120); GET: `active ? getLayer() : 0`
// (+0x11C). The one binding in the block that null-checks the active object.
namespace {
void objectLayerSet(int v)
{
    // ELF 0x087EB460; BF2.exe 0x00711F14; dedicated PE 0x006CBC70.
    (void)objectManager->getActiveObject();
    IObject* object = objectManager->getActiveObject();
    if (object)
        object->setLayer(static_cast<unsigned char>(v));
}
int objectLayerGet()
{
#if !DEDICATED
    objectManager->getActiveObject();
    return LocalActiveObject::getLayer();
#else
    (void)objectManager->getActiveObject();
    IObject* object = objectManager->getActiveObject();
    return object ? static_cast<int>(object->getLayer()) : 0;
#endif
}
} // namespace


// Reads or writes the active object's byte-sized group through an integer property.
// No active object makes the setter a no-op and the getter return zero.
namespace {
void objectGroupSet(int v)
{
    // ELF 0x087EBA50; BF2.exe 0x0071214E; dedicated PE 0x006CBF70.
    (void)objectManager->getActiveObject();
    IObject* object = objectManager->getActiveObject();
    if (object)
        object->setGroup(static_cast<unsigned char>(v));
}
int objectGroupGet()
{
#if !DEDICATED
    objectManager->getActiveObject();
    return LocalActiveObject::getGroup();
#else
    (void)objectManager->getActiveObject();
    IObject* object = objectManager->getActiveObject();
    return object ? static_cast<int>(object->getGroup()) : 0;
#endif
}
} // namespace


// Object.setIsDisabledRecursive <bool> - dedicated PE ctor sub_6CDB10 (vtable off_7FDB20, m_type = 0,
// argc 1, arg "bool", return "void", m_isDynamic = 0). isObjectActive sub_6CDC00 selects flag 1 and
// returns `getActiveObject() != 0` (ObjectManager vtable +0x90). Executor sub_6CDC90 -> sub_6CC160 ->
// sub_6D8D80 applies `updateFlags(selector, 0)` to the active object and every descendant, or
// `updateFlags(0, selector)` when clearing; the walk follows getChild (+0xEC) and the +0x2C sibling
// link. Selector 1 is OFIsDisabled: the sibling command setIsVisibleRecursive shares the same shape
// with selector 2 (OFIsVisible), fixing the mapping. `world::updateFlagsRecursive` is that walk.
namespace {
void objectSetIsDisabledRecursive(bool disable)
{
    const unsigned int mask = IObject::OFIsDisabled;
    updateFlagsRecursive(objectManager->getActiveObject(),
                         disable ? mask : 0u, disable ? 0u : mask);
}
} // namespace


// Reads or writes yaw/pitch/roll in degrees. Converts to negated ZXY Euler components
// and uses relative transforms when parented, absolute transforms otherwise.
namespace {
// ELF 0x087EC4F0; BF2.exe 0x007123FB; dedicated PE 0x006CC360:
// capture the vector before both queries and use the second receiver.
void objectRotationSet(Vec3 v)
{
    (void)objectManager->getActiveObject();
    IObject* object = objectManager->getActiveObject();
    Mat4 m = object->getParent() ? object->getRelativeTransformation()
                                 : object->getAbsoluteTransformation();
    setRotationZXY(m, -v.z, -v.y, -v.x);
    if (object->getParent())
        object->setRelativeTransformation(m);
    else
        object->setAbsoluteTransformation(m);
}
// BF2.exe 0x00712499; the image has no null guard.
Vec3 objectRotationGet()
{
#if DEDICATED
    (void)objectManager->getActiveObject();
#endif
    IObject* object = objectManager->getActiveObject();
#if !DEDICATED
    const Mat4& m = object->getTransformation();
#else
    const Mat4& m = object->getParent() ? object->getRelativeTransformation()
                                        : object->getAbsoluteTransformation();
#endif
    float z = 0.0f, x = 0.0f, y = 0.0f;
    getRotationZXY(m, z, x, y);
    Vec3 out;
    out.x = -y;
    out.y = -x;
    out.z = -z;
    return out;
}
} // namespace


// Player.active - get or select the active player. Written out rather than through a macro because
// the two argument counts differ in their return: argc 0 returns the active player, argc 1 sets it
// and publishes no value. Dedicated PE defaults 0x773610; ctor 0x6CFF50 (vtable off_7FE598,
// +0xA1 = 0); isObjectActive 0x4921F0 is unconditionally true; executor 0x6D0090 reads the active
// player through playerManager +0x80 / writes it through +0x84. A name argument resolves through
// playerManager->getPlayerFromName (PE parser 0x6DB5D0, slot +0x1C); the getter formats the player's
// name, or NoPlayer when null (PE formatter 0x6DB5A0). Registered on the objectManager/world-Module
// list, matching the retail translation unit.
BF2_CONSOLE_OBJECT("Player", 2, 0)
namespace {
class ConsoleClassPlayerActive : public ::dice::hfe::ConsoleObjectBaseImpl
{
public:
    ConsoleClassPlayerActive()
    {
        m_objectName     = ::dice::hfe::consoleDefaultName();
        m_access         = ::dice::hfe::consoleDefaultAccess();
        m_category       = ::dice::hfe::consoleDefaultCategory();
        m_functionName   = "active";
        m_type           = 1;
        m_minNoArgs      = 0;
        m_maxNoArgs      = 1;
        m_returnType     = "IPlayer*";
        m_hasReturnValue = false;
        m_isDynamic      = false;
        m_argTypes[0]    = "IPlayer*";
        m_argNeedsConversion[0] = (std::string(m_argTypes[0]) == "std::string") ? 0 : -1;
        ::dice::hfe::consoleBindingList(kObjectManagerConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; }
    virtual void executeObjectMethod()
    {
        if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue = playerManager->getActivePlayer();
        }
        else if (m_argCount == 1)
        {
            m_hasReturnValue = false;
            playerManager->setActivePlayer(BF2_CC_ARG(IPlayer*, 0));
        }
    }
    virtual std::string getReturnValueAsString() const
    {
        if (!m_hasReturnValue)
            return std::string();
        if (!m_returnValue)
            return std::string("NoPlayer");
        return m_returnValue->getName();
    }
    virtual void setArgFromString(int index, const std::string& value)
    {
        if (index == 1)
        {
            static IPlayer* s = 0;
            std::string name;
            std::istringstream in(value);
            in >> name;
            s = playerManager->getPlayerFromName(name);
            m_args[0] = reinterpret_cast<std::string*>(&s);
        }
    }
    BF2_CC_COMMON_HOOKS
private:
    IPlayer* m_returnValue;
};
} // namespace

// BF2.exe 0x714A2D / 0x714AB9: always active, static method, two strings, id -1.
BF2_CONSOLE_OBJECT("Player", 2, 0)
namespace {
class ConsoleClassPlayerCreate : public ConsoleObjectBaseImpl
{
public:
    ConsoleClassPlayerCreate()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "create";
        m_type = 0;
        m_minNoArgs = m_maxNoArgs = 2;
        m_returnType = "IPlayer*";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argTypes[0] = "std::string";
        m_argTypes[1] = "std::string";
    BF2_CC_TAIL(2, kObjectManagerConsoleTag)
    bool isObjectActive() const { return true; }
    void executeObjectMethod()
    {
        if (m_argCount != 2) return;
        // ELF 0x87F69B0 / BF2.exe 0x714AB9: capture both names before the manager call.
        const std::string className = BF2_CC_ARG(std::string, 0);
        const std::string name = BF2_CC_ARG(std::string, 1);
        m_hasReturnValue = true;
        m_returnValue = playerManager->createPlayer(className, name, -1);
    }
    void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(std::string, 2)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    IPlayer* m_returnValue;
};
}


// windManager.globalWindSpeed / globalWindDirection - dedicated PE defaults 0x772E9E
// ("WindManager", access 2, category 0); ctors 0x6C8BD0 / 0x6C8D80 (vtable off_7FC5A8 / off_7FC640,
// set/get properties, m_isDynamic = 1). isObjectActive 0x6C8E80 is `dword_89AE54 != 0` (windManager);
// executors 0x6C8D20 / 0x6C8F10 dispatch WindManager +0x1C/+0x20 (speed get/set) and +0x24/+0x28
// (direction get/set). Retail appends these to the objectManager/world-Module list (0x89B270).
BF2_CONSOLE_OBJECT("WindManager", 2, 0)
namespace {
WindManager* activeWindManager() { return static_cast<WindManager*>(windManager); }
void setGlobalWindSpeed(float speed) { activeWindManager()->setGlobalWindSpeed(speed); }
void setGlobalWindDirection(const Vec3& direction)
{
    activeWindManager()->setGlobalWindDirection(direction);
}
} // namespace


// objectTemplate.name - dedicated PE defaults 0x7733DE ("ObjectTemplate", access 2, category 0),
// registered on the objectManager/world-Module list (0x89B270). list belongs to ToolObject.
namespace {
IObjectTemplate* activeObjectTemplate()
{
    return objectTemplateManager->getActiveObjectTemplate();   // +0x50
}

} // namespace

BF2_CONSOLE_OBJECT("objectTemplate", 2, 0)
namespace {
void objectTemplateWriteBinary(const std::string& file) { objectTemplateManager->writeBinary(file); }
void objectTemplateReadBinary(const std::string& file) { objectTemplateManager->readBinary(file); }
}


// ctor 0x6CE090 (vtable off_7FDCE0, m_type = 2, argc 0, returns std::string, m_isDynamic = 1).
// isObjectActive 0x6CE130 = `getActiveObjectTemplate() != 0`; executor 0x6CE150 returns the active
// template's name.
namespace {
class ConsoleClassObjectTemplateName : public ConsoleObjectBaseImpl
{
public:
    ConsoleClassObjectTemplateName()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "name";
        m_type = 2;
        m_minNoArgs = 0;
        m_maxNoArgs = 0;
        m_returnType = "std::string";
        m_hasReturnValue = false;
        m_isDynamic = true;
        consoleBindingList(kObjectManagerConsoleTag).push_back(this);
    }
    bool isObjectActive() const override { return activeObjectTemplate() != 0; }
    void executeObjectMethod() override
    {
        if (m_argCount != 0) return;
        m_hasReturnValue = true;
        m_returnValue = activeObjectTemplate()->getName();
    }
    void setArgFromString(int, const std::string&) override { }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    std::string m_returnValue;
};
} // namespace

// Handed to the console registry by world::Module::init, the way the original registers 0x8B1B944.
ConsoleObjectList& objectManagerConsoleObjects()
{
    return consoleBindingList(kObjectManagerConsoleTag);
}

} // namespace world
} // namespace hfe
} // namespace dice

// ELF 0x087DCCFD: final defaults of this original TU.
BF2_CONSOLE_OBJECT("Player", 2, 0)

// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace world {
BF2_CONSOLE_OBJECT("windManager", 2, 0)
BF2_CONSOLE_PROPERTY_FN(globalWindSpeed, float, activeWindManager() != 0,
                        activeWindManager()->getGlobalWindSpeed(), setGlobalWindSpeed,
                        kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(globalWindDirection, Vec3, activeWindManager() != 0,
                        activeWindManager()->getGlobalWindDirection(), setGlobalWindDirection,
                        kObjectManagerConsoleTag)
BF2_CONSOLE_OBJECT("objectManager", 2, 0)
BF2_CONSOLE_PROPERTY(drawStats, int, objectManager, setDrawStats, getDrawStats, kObjectManagerConsoleTag)
BF2_CONSOLE_OBJECT("object", 2, 0)
// ELF ConsoleClass233..241; exact LightSource class 0xC4CA, not its template class.
// Executors 0x87E3070/0x87E3750; BF2.exe constructors 0x71044C/0x7105EC.
BF2_CONSOLE_PROPERTY_FN(direction, Vec3, activeSkyLight() != 0, activeSkyLight()->getDirection(), objectDirectionSet, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(scale, Vec3, activeSkyLight() != 0, activeSkyLight()->getScale(), objectScaleSet, kObjectManagerConsoleTag)
// ELF executor 0x87E3D60; BF2.exe constructor 0x71075C.
BF2_CONSOLE_PROPERTY_FN(attenuationRange1, float, activeSkyLight() != 0, activeSkyLight()->getAttenuationRange1(), objectAttenuationRange1Set, kObjectManagerConsoleTag)
// ELF executor 0x87E4350; BF2.exe constructor 0x710879.
BF2_CONSOLE_PROPERTY_FN(attenuationRange2, float, activeSkyLight() != 0, activeSkyLight()->getAttenuationRange2(), objectAttenuationRange2Set, kObjectManagerConsoleTag)
// ELF executor 0x87E4A10; BF2.exe constructor 0x710996.
BF2_CONSOLE_PROPERTY_FN(color, Vec3, activeSkyLight() != 0, activeSkyLight()->getColor(), objectColorSet, kObjectManagerConsoleTag)
// ELF executor 0x87E5020; BF2.exe constructor 0x710B06.
BF2_CONSOLE_PROPERTY_FN(HDRIntensity, float, activeSkyLight() != 0, activeSkyLight()->getHDRIntensity(), objectHDRIntensitySet, kObjectManagerConsoleTag)
// ELF executor 0x87E5610; BF2.exe constructor 0x710C23.
BF2_CONSOLE_PROPERTY_FN(coneAngle1, float, activeSkyLight() != 0, activeSkyLight()->getConeAngle1(), objectConeAngle1Set, kObjectManagerConsoleTag)
// ELF executor 0x87E5C00; BF2.exe constructor 0x710D40.
BF2_CONSOLE_PROPERTY_FN(coneAngle2, float, activeSkyLight() != 0, activeSkyLight()->getConeAngle2(), objectConeAngle2Set, kObjectManagerConsoleTag)
// ELF executor 0x87E61F0; BF2.exe constructor 0x710E5D.
BF2_CONSOLE_PROPERTY_FN(fov, float, activeSkyLight() != 0, activeSkyLight()->getFov(), objectFovSet, kObjectManagerConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(setAsSkyLight, consoleSetAsSkyLight, activeSkyLight() != 0,
                                   kObjectManagerConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(togglePause, objectTogglePause, activeEffectBundle() != 0, kObjectManagerConsoleTag)
namespace { ConsoleClassObjectTemplate s_consoleObjectTemplate; }
// ELF 0x087E7060; BF2.exe 0x007111B9; dedicated PE 0x006CA950:
// own the name before selecting the active object; GET copies its borrowed name.
BF2_CONSOLE_PROPERTY_FN_VALUE(name, std::string, objectManager->getActiveObject() != 0,
    objectManager->getActiveObject()->getName(),
    [](const std::string& name) { objectManager->getActiveObject()->setName(name); }, kObjectManagerConsoleTag)
// Object.absolutePosition - ConsoleClass247 (exec 0x87E7D60, 88 B): SET -> getActiveObject()->
// setAbsolutePosition(Vec3) (+0x70); GET -> getAbsolutePosition() (+0x6C) into the Vec3 return
// member (+0xA4). isObjectActive 0x87E7380: getActiveObject() != 0.
BF2_CONSOLE_PROPERTY_RANGE_INFO(absolutePosition, Vec3,
    objectManager->getActiveObject(), setAbsolutePosition, getAbsolutePosition, (Vec3{-4096, -4096, -4096}), (Vec3{4096, 4096, 4096}), (Vec3{0.001f, 0.001f, 0.001f}), kObjectManagerConsoleTag)
// ELF ConsoleClass248, executor 0x87E8A50; BF2.exe 0x711577/0x7116EF.
// Bounds are displayed but checkObjectRange is empty, even when clamping is requested.
BF2_CONSOLE_PROPERTY_RANGE_INFO(absolutePositionSecondary, Vec3, objectManager->getActiveObject(),
    setAbsolutePositionSecondary, getAbsolutePositionSecondary, (Vec3{-4096, -4096, -4096}),
    (Vec3{4096, 4096, 4096}), (Vec3{0.001f, 0.001f, 0.001f}), kObjectManagerConsoleTag)
// Object.isOvergrowth - ConsoleClass249 (exec 0x87E9000, 87 B): setIsOvergrowth (+0x12C) /
// getIsOvergrowth (+0x130); the bool return member packs at +0xA2.
// BF2.exe 0x00711831; dedicated PE 0x006CB260: capture before receiver selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(isOvergrowth, bool, objectManager->getActiveObject() != 0,
    objectManager->getActiveObject()->getIsOvergrowth(),
    [](bool value) { objectManager->getActiveObject()->setIsOvergrowth(value); }, kObjectManagerConsoleTag)
// Object.notInAI - ConsoleClass250 (base 0x8B1C7E0, exec 0x87E9590, active 0x87E92A0): SET ->
// setNotInAI(bool) (+0x134, IObject slot 77); GET -> getNotInAI() (+0x138, slot 78) into the +0xA2
// bool return member. SET is the lower slot here and GET the higher, the reverse of
// disableChildren below - IObject's declaration order, not a reading error.
// BF2.exe 0x0071195C; dedicated PE 0x006CB430: capture before receiver selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(notInAI, bool, objectManager->getActiveObject() != 0,
    objectManager->getActiveObject()->getNotInAI(),
    [](bool value) { objectManager->getActiveObject()->setNotInAI(value); }, kObjectManagerConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(setLightSourceMask, objectSetLightSourceMask, objectManager->getActiveObject() != 0, int, kObjectManagerConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getLightSourceMask, consoleGetLightSourceMask, int,
                                objectManager->getActiveObject() != 0, kObjectManagerConsoleTag)
// Object.disableChildren - ConsoleClass253 (base 0x8B1CA20, exec 0x87EA270, active 0x87E9F80):
// SET -> setDisableChildren(bool) (+0x148, IObject slot 82); GET -> getDisableChildren() (+0x144,
// slot 81). No null guard in either arm - it dereferences what isObjectActive vouched for, the
// block's majority behaviour.
// BF2.exe 0x00711C00; dedicated PE 0x006CB850: capture before receiver selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(disableChildren, bool, objectManager->getActiveObject() != 0,
    objectManager->getActiveObject()->getDisableChildren(),
    [](bool value) { objectManager->getActiveObject()->setDisableChildren(value); }, kObjectManagerConsoleTag)
// ELF ConsoleClass254, executor 0x87EA8D0; BF2.exe constructor 0x711C6D.
BF2_CONSOLE_PROPERTY_FN(rotationSecondary, Vec3, objectManager->getActiveObject() != 0,
                        objectManager->getActiveObject()->getRotationSecondary(), objectRotationSecondarySet, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED_T(layer, int,
    objectManager->getActiveObject() != 0, objectLayerGet(), objectLayerSet, 0, 20, 1, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(group, int, objectManager->getActiveObject() != 0, objectGroupGet(), objectGroupSet, kObjectManagerConsoleTag)
// ELF ConsoleClass259 registers this name and mask (0x87EBE80).
// BF2.exe constructor 0x7121ED shares executor 0x7131F2 with its later duplicate.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setIsInTweakModeRecursive, objectFlagRecursiveSet<0x10000>,
                                   objectFlagActive(0x10000), bool, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(rotation, Vec3, objectManager->getActiveObject() != 0, objectRotationGet(), objectRotationSet, kObjectManagerConsoleTag)
// Reads or writes the active object's absolute transform using the Mat4 text format.
// ELF 0x087ECE80; BF2.exe 0x00712669; dedicated PE 0x006CC6D0:
// snapshot all sixteen words before selecting the object.
BF2_CONSOLE_PROPERTY_FN_VALUE(absoluteTransformation, Mat4, objectManager->getActiveObject() != 0,
    objectManager->getActiveObject()->getAbsoluteTransformation(),
    [](const Mat4& value) { objectManager->getActiveObject()->setAbsoluteTransformation(value); }, kObjectManagerConsoleTag)
// ELF ConsoleClass263, executor 0x87ED9F0; BF2.exe constructor 0x7126E2.
BF2_CONSOLE_METHOD_4_STATIC_ACTIVE(initGrid, consoleObjectInitGrid, objectManager != 0,
                                   Vec2, Vec2, int, Vec3, kObjectManagerConsoleTag)
// ELF ConsoleClass266, executor 0x87EDF90; BF2.exe constructor 0x712958.
BF2_CONSOLE_PROPERTY_FN(isVisible, bool, objectFlagActive(2), objectFlagGet(2), objectFlagSet<2>, kObjectManagerConsoleTag)
// ELF ConsoleClass270, executor 0x87EE5A0; BF2.exe constructor 0x712B09.
BF2_CONSOLE_PROPERTY_FN(hasUpdate, bool, objectFlagActive(0x800), objectFlagGet(0x800), objectFlagSet<0x800>, kObjectManagerConsoleTag)
// ELF ConsoleClass271, executor 0x87EEBB0; BF2.exe constructor 0x712C89.
BF2_CONSOLE_PROPERTY_FN(hasCollision, bool, objectFlagActive(0x100), objectFlagGet(0x100), objectFlagSet<0x100>, kObjectManagerConsoleTag)
// ELF ConsoleClass272, executor 0x87EF1C0; BF2.exe constructor 0x712E09.
BF2_CONSOLE_PROPERTY_FN(isInGrid, bool, objectFlagActive(0x400), objectFlagGet(0x400), objectFlagSet<0x400>, kObjectManagerConsoleTag)
// ELF ConsoleClass273, executor 0x87EF7D0; BF2.exe constructor 0x712F89.
BF2_CONSOLE_PROPERTY_FN(isSaveable, bool, objectFlagActive(0x20000), objectFlagGet(0x20000), objectFlagSet<0x20000>, kObjectManagerConsoleTag)
// ELF ConsoleClass277 0x87EFC30 / BF2.exe constructor 0x713109: retain the duplicate
// immediately before setIsVisibleRecursive; registry enumeration exposes both entries.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setIsInTweakModeRecursive, objectFlagRecursiveSet<0x10000>,
                                   objectFlagActive(0x10000), bool, kObjectManagerConsoleTag)
// ELF ConsoleClass278, executor 0x87F0030; BF2.exe constructor 0x71323A.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setIsVisibleRecursive, objectFlagRecursiveSet<2>,
                                   objectFlagActive(2), bool, kObjectManagerConsoleTag)
// ELF ConsoleClass279, executor 0x87F0430; BF2.exe constructor 0x713340.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setIsSaveableRecursive, objectFlagRecursiveSet<0x20000>,
                                   objectFlagActive(0x20000), bool, kObjectManagerConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setIsDisabledRecursive, objectFlagRecursiveSet<1>,
                                   objectFlagActive(1), bool, kObjectManagerConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 0)
// BF2.exe 0x713574 / 0x7135E5 and 0x713699 / 0x713716. Both manager methods
// target the empty 0x5AB2A0 body in the client, as in the dedicated images.
// ELF 0x87F0C60/0x87F1060 / BF2.exe 0x7135E5/0x713716: own the filename before dispatch.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(writeBinary, objectTemplateWriteBinary,
                                   objectTemplateManager != 0, std::string, kObjectManagerConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(readBinary, objectTemplateReadBinary,
                                   objectTemplateManager != 0, std::string, kObjectManagerConsoleTag)
namespace { ConsoleClassObjectTemplateName s_consoleObjectTemplateName; }
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)
// ELF 0x87F1C20 / BF2.exe 0x713902: own class and template names before result publication.
BF2_CONSOLE_METHOD_2_VALUE_RET(create, consoleObjectTemplateCreate, IObjectTemplate*, std::string, std::string, kObjectManagerConsoleTag)
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(listTemplateClasses, objectTemplateManager_listTemplateClasses, std::string,
                                       true, kObjectManagerConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 11)
BF2_CONSOLE_PROPERTY_FN(saveInSeparateFile, bool, objTemplFlagActive<0x1>(), objTemplFlagGet<0x1>(), objTemplFlagSet<0x1>, kObjectManagerConsoleTag)
// createNotInGrid and createInvisible set/clear template flag bits 2 and 4 (dedicated PE executors
// 0x6CE8C0 / 0x6CEAE0); makeScript writes them back from the same bits.
BF2_CONSOLE_PROPERTY_FN(createNotInGrid, bool, objTemplFlagActive<0x2>(), objTemplFlagGet<0x2>(), objTemplFlagSet<0x2>, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(createInvisible, bool, objTemplFlagActive<0x4>(), objTemplFlagGet<0x4>(), objTemplFlagSet<0x4>, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(saveInSeparateFile, bool, objTemplFlagActive<0x1>(), objTemplFlagGet<0x1>(), objTemplFlagSet<0x1>, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(createVisibleInEditor, bool, objTemplFlagActive<0x8>(), objTemplFlagGet<0x8>(), objTemplFlagSet<0x8>, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(isNotSaveable, bool, objTemplFlagActive<0x10>(), objTemplFlagGet<0x10>(), objTemplFlagSet<0x10>, kObjectManagerConsoleTag)
// Template flags include use tracking and editor creation. Object initialization marks
// templates used; createdInEditor lets makeScript emit create when the other save flags permit it.
BF2_CONSOLE_PROPERTY_FN(templateHasBeenUsed, bool, objTemplFlagActive<0x20>(), objTemplFlagGet<0x20>(), objTemplFlagSet<0x20>, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(createdInEditor, bool, objTemplFlagActive<0x80>(), objTemplFlagGet<0x80>(), objTemplFlagSet<0x80>, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(isDestructable, bool, objTemplFlagActive<0x200>(), objTemplFlagGet<0x200>(), objTemplFlagSet<0x200>, kObjectManagerConsoleTag)
// Template flag 0x800: the BundledMesh and SkinnedMesh drawers make an object a dynamic-shadow caster
// and receiver only when its root template carries it. PE constructor 0x714635 (built right after
// isDestructable's 0x7144C8), isObjectActive 0x7146A6, executor 0x71471B with the flag helpers
// 0x713BF0 (get, getFlags +0x44) and 0x713C0C (set, updateFlags +0x48); ELF ConsoleClass367 of
// this TU, executor 0x87F5620, isObjectActive 0x87F5320. ModuleWorldObjTemplBase.cpp registers a
// LightSource row of the same name. This TU's list registers first in both images (world::Module
// inits before GameLogicObjTemplBaseModule: BF2.exe module vtables stored at 0x44762F / 0x447B19,
// lists 0xA09380 / 0x9C8498; ELF 0x813B310 / 0x813B63B, lists 0x8B1B944 / 0x8AF17A4), and the
// lookup takes the first active row, so this row also answers for LightSource templates.
BF2_CONSOLE_PROPERTY_FN(castsDynamicShadow, bool, objTemplFlagActive<0x800>(), objTemplFlagGet<0x800>(), objTemplFlagSet<0x800>, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(hasRelativeOffset, bool, objTemplFlagActive<0x1000>(), objTemplFlagGet<0x1000>(), objTemplFlagSet<0x1000>, kObjectManagerConsoleTag)
BF2_CONSOLE_PROPERTY_FN(preCacheObject, bool, objectTemplateManager->getActiveObjectTemplate() != 0, objTemplPreCacheObjectGet(), objTemplPreCacheObjectSet, kObjectManagerConsoleTag)
BF2_CONSOLE_OBJECT("Player", 2, 0)
namespace { ConsoleClassPlayerCreate s_consolePlayerCreate; }
namespace { ConsoleClassPlayerActive s_consoleClassPlayerActive; }
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(listPlayerClasses, playerManager_listTemplateClasses, std::string,
                                       true, kObjectManagerConsoleTag)
// ELF ConsoleClass438, executor 0x87F7790; BF2.exe constructor 0x714DC3.
BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE(list, playerManager_list, std::string, true, kObjectManagerConsoleTag)
// ELF ConsoleClass439, executor 0x87F7D40; BF2.exe constructor 0x714E5E.
BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE(saveAll, consolePlayerSaveAll, bool, true,
                                        std::string, std::string("level/players.con"), kObjectManagerConsoleTag)
BF2_CONSOLE_OBJECT("player", 2, 0)
// ELF ConsoleClass440, executor 0x87F8350; BF2.exe constructor 0x714FC7.
BF2_CONSOLE_PROPERTY_FN(isAi, bool, playerFlagActive(g_playerFlagBit0), playerFlagGet(g_playerFlagBit0), playerIsAiSet, kObjectManagerConsoleTag)
// ELF ConsoleClass441, executor 0x87F8990; BF2.exe constructor 0x7151B7.
BF2_CONSOLE_PROPERTY_FN(isNetwork, bool, playerFlagActive(g_playerFlagBit1), playerFlagGet(g_playerFlagBit1), playerIsNetworkSet, kObjectManagerConsoleTag)
// ELF ConsoleClass442, executor 0x87F8E70; BF2.exe constructor 0x71534B.
BF2_CONSOLE_PROPERTY_READONLY(name, std::string, playerManager->getActivePlayer() != 0,
                               playerManager->getActivePlayer()->getName(), kObjectManagerConsoleTag)
// ELF ConsoleClass443, executor 0x87F93F0; BF2.exe constructor 0x7153FD; seat defaults to -1.
BF2_CONSOLE_PROPERTY_FN(vehicle, IObject_ptrproxy, playerManager->getActivePlayer() != 0,
                        consolePlayerVehicleGet(), consolePlayerVehicleSet, kObjectManagerConsoleTag)
// ELF ConsoleClass444, executor 0x87F9B70; BF2.exe constructor 0x715537; preserves the bool result.
BF2_CONSOLE_METHOD_2_RET_ACTIVE(setVehicleWithInputId, consolePlayerSetVehicleWithInputId, bool,
                                playerManager->getActivePlayer() != 0, IObject_ptrproxy, int, kObjectManagerConsoleTag)
BF2_CONSOLE_OBJECT("Player", 2, 0)
} } } // namespace dice::hfe::world
