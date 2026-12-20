#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../../Platform/NumericPolicyCheck.h"
#endif

// Object/template console administration. Source path attested by __FILE__.
// Unrecovered archive read/write interfaces remain explicit aborting frontiers.

#include "ObjectTemplateAdm.h"
#include "../../../Platform/X87Compat.h"
#if defined(_WIN32)
#include <windows.h>
#elif !DEDICATED
#include <dirent.h>
#include <sys/stat.h>
#endif

#include "../../../Core/Ids.h"                          // io::IID_IConsoleSaveable
#include "../../../Game/IGame.h"                        // game / IGame::destroyObject
#include "../../../Game/Objects/IObject.h"
#include "../../../Game/Objects/IObjectTemplate.h"
#include "../../../IO/Console/IConsoleSaveable.h"
#include "../../../IO/Stream/MemStream.h"
#include "../../../Math/Mat4.h"
#include "../ObjectManager.h"
#include "../ObjectUtil.h"
#include "../ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Game/Objects/Base/BundleTemplate.h"
#include "../../../Core/Debug.h"
#include "../../../Core/Hash.h"
#include "../../../Core/StringUtil.h"
#include "../../../IO/File/File.h"
#include "../../../IO/File/FileManager.h"
#include "../../../IO/Network/NetworkableInfo.h"
#if !DEDICATED
#include "../../../Geom/GeometryTemplateManager.h"
#endif
#include "../../../IO/Console/Console.h"
#include "../../../Game/Objects/ObjectLayoutAccess.h"
#include "../../../Game/Objects/TemplateLeaves.h"
#include "../../../Game/Objects/IEntryPointObject.h"
#include "../../../Geom/IScaleable.h"
#include "../../../Platform/X87Compat.h"

#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <sstream>

namespace dice {
namespace hfe {

#if !DEDICATED
extern IBase* g_geometryTemplateManager; // BF2Render.cpp, BF2.exe ds:0x009A5578.
#endif
namespace io {
extern IBase* networkableInfoManager;
}

// The ELF hierarchy signatures name StringHash<T>; its inlined operations and destructor use
// Hash<std::string, T, StringHashFunc>, with no additional state.
template <typename T> class StringHash : public Hash<std::string, T, StringHashFunc> {};

namespace tool {

const char* const DefaultLayer = "main";             // 0x898B9C4 -> 0x88CB145 "main"

ObjectTemplateAdm objectTemplateAdm;                 // the TU's static init constructs it

// the two flag bytes, 128 empty layers, the first named DefaultLayer, +0x404 = 0.
ObjectTemplateAdm::ObjectTemplateAdm()
{
    m_flag0 = 0;
    m_flag1 = 0;
    for (int i = 0; i < 128; ++i)
        m_layers[i].hidden = false;
    std::string defaultLayer(DefaultLayer);
    Layer first;
    first.name = defaultLayer;
    first.hidden = false;
    m_layers[0].name.assign(first.name);
    m_layers[0].hidden = first.hidden;
}

// ELF 0x083331F0 releases the stream before destroying the layer strings.
ObjectTemplateAdm::~ObjectTemplateAdm()
{
    if (m_memStream)
        m_memStream->release();
}

// createObject - 0x832A4D0, 778 B, read at the instruction level (the transform choice and the
// setRotationZXY argument order are what matter). Object.create's target.
world::IObject* ObjectTemplateAdm::createObject(const world::IObjectTemplate* objectTemplate,
                                                const Vec3& position, const Vec3& rotation)
{
    std::string unused;                              // the ELF constructs and destroys one
    world::IObject* object = 0;
    if (objectTemplate)
    {
        world::objectTemplateManager->setActiveObjectTemplate(objectTemplate);           // +0x54
        if (world::objectTemplateManager->getActiveObjectTemplate())                     // +0x50
        {
            object = world::objectTemplateManager->getActiveObjectTemplate()->createObject();   // template +0x54
            if (object)
            {
                object->setAbsolutePosition(position);                                    // +0x70
                Mat4 m = object->getParent() ? object->getRelativeTransformation()        // +0xE8
                                             : object->getAbsoluteTransformation();       // +0x84
                // (Mat4&, zDegrees, xDegrees, yDegrees) <- (-rot.z, -rot.y, -rot.x): the .con
                // triple is yaw/pitch/roll = about Y / about X / about Z, each negated.
                setRotationZXY(m, -rotation.z, -rotation.y, -rotation.x);
                if (object->getParent())
                    object->setRelativeTransformation(m);                                 // +0xEC
                else
                    object->setAbsoluteTransformation(m);                                 // +0x8C
                object->updateFlags(0x20000u, 0u);                                        // +0x60
                object->init();                                                           // +0x20
            }
            activateObject(object, false);
            return object;
        }
    }
    activateObject(0, false);
    return 0;
}


world::IObject* ObjectTemplateAdm::createObject(const world::IObjectTemplate* objectTemplate,
                                                const Vec3& position)
{
    Vec3 rotation; rotation.x = rotation.y = rotation.z = 0.0f;
    return createObject(objectTemplate, position, rotation);
}


world::IObject* ObjectTemplateAdm::createObject(const world::IObjectTemplate* objectTemplate)
{
    Vec3 position; position.x = position.y = position.z = 0.0f;
    Vec3 rotation; rotation.x = rotation.y = rotation.z = 0.0f;
    return createObject(objectTemplate, position, rotation);
}


bool ObjectTemplateAdm::activateObject(world::IObject* object, bool toggle)
{
    if (object && !object->getTemplate())
        return false;
    if (toggle && world::objectManager->getActiveObject()
        && world::objectManager->getActiveObject() == object)
    {
        world::objectManager->setActiveObject(0);
    }
    else
    {
        world::objectManager->setActiveObject(object);
        if (object)
            world::objectTemplateManager->setActiveObjectTemplate(object->getTemplate());
    }
    return true;
}


bool ObjectTemplateAdm::setActiveObject(world::IObject* object)
{
    return activateObject(object, false);
}

// Preview commands forward their message to a nonnull object with zero data and false
// propagation. Used by start, stop, forceStart, and forceStop console commands.

void ObjectTemplateAdm::start(world::IObject* object)
{
    if (object)
        object->handleMessage(static_cast<world::TemplateMessage>(0), 0, false);
}


void ObjectTemplateAdm::stop(world::IObject* object)
{
    if (object)
        object->handleMessage(static_cast<world::TemplateMessage>(1), 0, false);
}


void ObjectTemplateAdm::forceStart(world::IObject* object)
{
    if (object)
        object->handleMessage(static_cast<world::TemplateMessage>(0x40), 0, false);
}


void ObjectTemplateAdm::forceStop(world::IObject* object)
{
    if (object)
        object->handleMessage(static_cast<world::TemplateMessage>(0x41), 0, false);
}

// Selects the active template after the required class lookups, even when a lookup misses.
world::IObjectTemplate* ObjectTemplateAdm::setActiveObjectTemplate(const world::IObjectTemplate* objectTemplate)
{
    world::objectTemplateManager->setActiveObjectTemplate(objectTemplate);       // +0x54
    return world::objectTemplateManager->getActiveObjectTemplate();              // +0x50
}

void ObjectTemplateAdm::setActiveObjectTemplate(const std::string& className,
                                                const world::IObjectTemplate* objectTemplate)
{
    world::objectTemplateManager->getClassIDFromTemplateClassName(className);    // +0x20 - result dropped
    if (objectTemplate)
    {
        std::string resolvedName =                                               // +0x1C - built, dropped
            world::objectTemplateManager->getClassNameFromTemplateClassID(objectTemplate->getClassID());
        (void)resolvedName;
    }
    world::objectTemplateManager->setActiveObjectTemplate(objectTemplate);       // +0x54
}


world::IObject* ObjectTemplateAdm::getObjectFromName(const std::string& name)
{
    if (!name.empty())
        return world::objectManager->getObjectFromNameHash(name);
    return world::objectManager->getActiveObject();
}

// "" -> the active template, else the name lookup.
const world::IObjectTemplate* ObjectTemplateAdm::getTemplateFromName(const std::string& name)
{
    if (name.empty())
        return world::objectTemplateManager->getActiveObjectTemplate();
    return world::objectTemplateManager->getTemplate(name);
}

// ELF 0x08329D10: resolve the object's IConsoleSaveable face and let it
// write the script into the stream. Returns whether a writer ran.
bool makeConsoleScript(const IBase* object, io::IStream* stream)
{
    if (!object || !stream)
        return false;
    io::IConsoleSaveable* saveable = static_cast<io::IConsoleSaveable*>(
        object->queryInterface(io::IID_IConsoleSaveable));
    if (!saveable)
        return false;
    return saveable->makeScript(stream);
}

// ELF 0x08329D60: return the bytes the writer left in the stream.
// [CHOSEN, not recovered] Retail fix "tool::getAsString no longer writes past its string"
// (docs/retail-fixes.md). This body is deliberately not the shipped one. The shipped body sizes the
// result with the strlen-based std::string(const char*) constructor, then writes a NUL at _M_p +
// getSize() (the valgrind "Invalid write of size 1" overrun): whenever getSize() exceeds
// strlen(getPtr()) that write runs past the string's allocation. This version copies getSize()
// bytes instead, which is byte-for-byte identical for the script text these callers produce (no
// embedded NUL, so size == strlen) and avoids the out-of-bounds write. Restore the shipped
// construction only with evidence that the overrun is wanted.
std::string getAsString(io::IMemStream* stream)
{
    const unsigned int size = static_cast<unsigned int>(stream->getSize());
    if (!size)
        return std::string();
    return std::string(static_cast<const char*>(stream->getPtr()), size);
}

// ObjectTemplateAdm::getTemplateType (ELF 0x6a8060): the registered class name, or the shipped
// miss text when no template is selected.
std::string ObjectTemplateAdm::getTemplateType(const world::IObjectTemplate* objectTemplate)
{
    std::ostringstream out;
    if (objectTemplate)
        out << world::objectTemplateManager->getClassNameFromTemplateClassID(objectTemplate->getClassID());
    else
        out << "No object template";
    return out.str();
}

// ObjectTemplateAdm::getObjectTemplateInfo (ELF 0x6a7db0): `"<name>" of primitive <class>`.
std::string ObjectTemplateAdm::getObjectTemplateInfo(const world::IObjectTemplate* objectTemplate)
{
    std::ostringstream out;
    if (objectTemplate)
        out << "\"" << objectTemplate->getName() << "\" of primitive "
            << world::objectTemplateManager->getClassNameFromTemplateClassID(objectTemplate->getClassID());
    else
        out << "No object template";
    return out.str();
}

// ObjectTemplateAdm::getObjectInfo (ELF 0x6a9390): one object row. The template part is the full
// getObjectTemplateInfo text, not the bare template name. Unnamed objects print Untitled.
std::string ObjectTemplateAdm::getObjectInfo(const world::IObject* object)
{
    std::ostringstream out;
    if (object)
    {
        const std::string& name = object->getName();
        if (!name.empty())
            out << "\"" << name << "\"";
        else
            out << "\"Untitled\"";
        out << " with ID " << object->getObjectId()
            << " of template " << getObjectTemplateInfo(object->getTemplate());
    }
    else
        out << "No object";
    return out.str();
}

// ObjectTemplateAdm::listObjectsOfTemplate (ELF 0x6ab520): every grid object whose template pointer
// matches, one getObjectInfo row plus a newline each.
std::string ObjectTemplateAdm::listObjectsOfTemplate(const world::IObjectTemplate* objectTemplate)
{
    std::string result;
    const std::map<unsigned int, world::IObject*>& objects =
        world::objectManager->getAllObjectsFromGrid();
    for (std::map<unsigned int, world::IObject*>::const_iterator it = objects.begin();
         it != objects.end(); ++it)
    {
        world::IObject* object = it->second;
        if (object->getTemplate() == objectTemplate)
            result += getObjectInfo(object) + "\n";
    }
    return result;
}

// ObjectTemplateAdm::initMemStream (ELF 0x08330340): create the admin's owned memory stream once
// through the CID_MemStream factory, or clear the existing one so the next writer starts at zero.
void ObjectTemplateAdm::initMemStream()
{
    if (m_memStream)
        m_memStream->clear();
    else
        m_memStream.create(io::CID_MemStream);
}

// ObjectTemplateAdm::printObjectCreationScript (ELF 0x08330930): write the object's script into the
// admin's stream, then read it back as text.
// BF2.exe 0x007314A0 (folded with the template variant).
std::string ObjectTemplateAdm::printObjectCreationScript(world::IObject* object)
{
    initMemStream();
    makeConsoleScript(object, m_memStream);
    return getAsString(m_memStream);
}

// ObjectTemplateAdm::printTemplateCreationScript (ELF 0x08330380): the template variant.
// BF2.exe 0x007314A0. MemStream CID/IID at 911B08/911A4C; IConsoleSaveable at911A80.
std::string ObjectTemplateAdm::printTemplateCreationScript(const world::IObjectTemplate* objectTemplate)
{
    initMemStream();
    makeConsoleScript(objectTemplate, m_memStream);
    return getAsString(m_memStream);
}

// ObjectTemplateAdm::deleteObject (ELF 0x6a8980): the shipped body reads the active-object cursor
// (and drops it), routes the removal through the game singleton, then clears the cursor when it
// named the object.
void ObjectTemplateAdm::deleteObject(world::IObject* object)
{
    if (!object)
        return;
    world::objectManager->getActiveObject();
    if (game)
        game->destroyObject(object);                                        // IGame +0xA0
    if (object == world::objectManager->getActiveObject())
        world::objectManager->setActiveObject(0);                           // +0x94
}

// ObjectTemplateAdm::deleteTemplate (ELF 0x6a7570): destroy every object of the template, remove
// the template, then clear the active-template cursor when it named the removed template.
void ObjectTemplateAdm::deleteTemplate(const world::IObjectTemplate* objectTemplate)
{
    if (!objectTemplate)
        return;
    const std::map<unsigned int, world::IObject*>& objects =
        world::objectManager->getAllObjectsFromGrid();
    for (std::map<unsigned int, world::IObject*>::const_iterator it = objects.begin();
         it != objects.end(); ++it)
    {
        if (it->second->getTemplate() == objectTemplate && game)
            game->destroyObject(it->second);                                // IGame +0xA0
    }
    world::objectTemplateManager->deleteTemplate(                            // +0x44
        const_cast<world::IObjectTemplate*>(objectTemplate));
    if (objectTemplate == world::objectTemplateManager->getActiveObjectTemplate())
        world::objectTemplateManager->setActiveObjectTemplate(0);            // +0x54
}

// ELF 0x083330A0 initializes these independently of the administrator instance.
std::string ObjectTemplateAdm::mActiveLayer = "None";
int ObjectTemplateAdm::mActiveLayerId = -1;
std::string ObjectTemplateAdm::mDefaultSaveObjectFile = "level/Objects.con";
std::string ObjectTemplateAdm::mDefaultSaveObjectTemplateFile = "object/ObjectTemplates.con";

// ELF 0x0832A070.
std::string ObjectTemplateAdm::listMeshes()
{
    std::string result;
    std::list<io::FileInfo> files;
    io::fileManager->findFiles("mesh/", true, files);
    for (auto it = files.begin(); it != files.end(); ++it)
    {
        result += it->name.substr(0, static_cast<unsigned int>(it->name.size()) - 4);
        result += "\n";
    }
    return result;
}

// ELF 0x0832A290.
std::string ObjectTemplateAdm::listTextures()
{
    std::string result;
    std::list<io::FileInfo> files;
    io::fileManager->findFiles("texture/", true, files);
    for (auto it = files.begin(); it != files.end(); ++it)
    {
        result += it->name;
        result += "\n";
    }
    return result;
}

// ELF 0x0832A7E0 inserts object pointers, rather than getObjectInfo text.
std::string ObjectTemplateAdm::listObjects()
{
    std::stringstream out;
    const auto& objects = world::objectManager->getAllObjectsFromGrid();
    for (auto it = objects.begin(); it != objects.end(); ++it)
        if (it->second->getTemplate())
            out << static_cast<const void*>(it->second) << "\n";
    return out.str();
}

// ELF 0x0832ABA0; BF2.exe 0x732300. Both walk the global template list in order and
// compare the prefix without case: ELF 0x0832AE45 -> compareIgnoreCase 0x083D0580
// (strncasecmp); BF2.exe 0x73235D -> 0x431190 (_strnicmp). Empty prefixes match all.
std::string ObjectTemplateAdm::listTemplates(const std::string& prefix)
{
    std::stringstream out;
    // The qualified, nonvirtual accessor is the ELF +0x30 field view (0x08324530).
    const auto& templates = *world::objectTemplateManager->world::ObjectTemplateManager::getGlobalTemplateList();
    for (auto it = templates.begin(); it != templates.end(); ++it)
        if (compareIgnoreCase(prefix.c_str(), (*it)->getName().c_str(),
                              static_cast<int>(prefix.size())) == 0)
            out << (*it)->getName() << "\n";
    return out.str();
}

// ELF 0x0832AEB0 / BF2.exe 0x007323C0 release templates in list order, then clear the list and name index.
// The ID index, provenance, active cursor and ID counters remain unchanged.
void ObjectTemplateAdm::deleteAllTemplates()
{
    world::ObjectTemplateManager* manager = world::objectTemplateManager;
    auto& templates = manager->m_globalTemplateList;
    for (auto it = templates.begin(); it != templates.end(); ++it)
        (*it)->release();
    templates.clear();
    manager->m_objTemplateNameHashes.clear();
}

// ELF 0x0832AFB0 advances the iterator before destruction.
void ObjectTemplateAdm::deleteAllObjects()
{
    setActiveObject(0);
    const auto& objects = world::objectManager->getAllObjectsFromGrid();
    for (auto it = objects.begin(); it != objects.end(); )
    {
        world::IObject* object = it->second;
        ++it;
        if (game)
            game->destroyObject(object);
    }
}

// ELF 0x0832B040 diagnoses the broken tool and recursively strips path components;
// it never creates a directory, even if the diagnostic is filtered.
void makeDirectory(std::string path)
{
    Debug(DebugTypeError, "Scene/Object/ToolObject/ObjectTemplateAdm.cpp", 375, "")
        << "dep: this a broken function--don't use it";
    std::string::size_type separator = path.find('\\');
    if (separator == std::string::npos)
        separator = path.find('/');
    if (separator != std::string::npos)
    {
        std::string directory = path.substr(0, separator + 1);
        if (!directory.empty())
            makeDirectory(path.substr(separator + 1));
    }
}

// ELF 0x0832B280 ignores its second argument and uses the defining script's path.
bool ObjectTemplateAdm::saveTemplate(const world::IObjectTemplate* objectTemplate,
                                     const std::string&)
{
    StringHash<std::string> saved;
    std::string name = objectTemplate->getName();
    std::string path = world::objectTemplateManager->getWorkingFolderAndFile(name);
    if (path.empty())
    {
        if (objectTemplate->getClassID() == 0x9474 || objectTemplate->getClassID() == 0x9484 ||
            objectTemplate->getClassID() == 0x9485 || objectTemplate->getClassID() == 0x9486)
            path = "Objects/Effects/" + objectTemplate->getName() + "/Effects.con";
        else
            path = "Objects/" + objectTemplate->getName() + ".con";
    }
    if (!(objectTemplate->getFlags() & 1))
        return false;
    const std::string& key = objectTemplate->getName();
    const unsigned int bucket = saved.bucketOf(key);
    if (saved.exists(key, bucket))
        return false;
    saved.insert(key, std::string(), bucket);
    io::File file;
    auto separator = path.rfind('\\');
    if (separator == std::string::npos)
        separator = path.rfind('/');
    std::string directory = path.substr(0, separator + 1);
    makeDirectory(directory);
    if (!file.open(path, static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0))
        return false;
    saveTemplateHierarchy(file.getStream(), objectTemplate, saved);
    return true;
}

// ELF 0x0832B860 expands include directives and restores the parent's working path afterwards.
void addFile(const std::string& path, io::File& destination)
{
    if (path.empty())
        return;
    io::File source;
    if (!source.open(path, static_cast<io::FileMode>(2), static_cast<io::FileAccess>(0), 0))
        return;
    auto separator = path.rfind('\\');
    if (separator == std::string::npos)
        separator = path.rfind('/');
    std::string directory = path.substr(0, separator + 1);
    destination.write("console.workingPath " + directory + "\r\n");
    int failures = 0;
    for (;;)
    {
        std::string line;
        if (!source.read(line, '\n'))
        {
            if (failures++ > 3)
                break;
        }
        else
        {
            failures = 0;
            if (compareIgnoreCase(std::string("rem"), line, 3) != 0 &&
                line != "\r\n" && line != "\r" && line != "\n")
            {
                if (compareIgnoreCase(std::string("include"), line, 7) == 0)
                {
                    addFile(directory + line.substr(8, static_cast<unsigned int>(line.size()) - 9), destination);
                    destination.write("console.workingPath " + directory + "\r\n");
                }
                else
                    destination.write(line + "\r\n");
            }
        }
    }
}

// ELF 0x0832C5E0; the supplied path is unused.
bool ObjectTemplateAdm::saveVehicleTemplate(const world::IObjectTemplate* objectTemplate,
                                            const std::string&)
{
    StringHash<std::string> saved;
    std::string name = objectTemplate->getName();
    if (!(objectTemplate->getFlags() & 1))
        return false;
    const std::string& key = objectTemplate->getName();
    const unsigned int bucket = saved.bucketOf(key);
    if (saved.exists(key, bucket))
        return false;
    saved.insert(key, std::string(), bucket);
    io::File file;
    if (file.open("Objects/Vehicles/Assembly/" + objectTemplate->getName() + "/Objects.con",
                  static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0) != true)
        return false;
    saveVehiclesTemplateHierarchy(file.getStream(), objectTemplate, saved);
    return true;
}

// ELF 0x0832C8B0 includes the null guard absent from saveVehicleTemplate.
bool ObjectTemplateAdm::saveTemporaryVehicleTemplate(const world::IObjectTemplate* objectTemplate,
                                                     const std::string&)
{
    StringHash<std::string> saved;
    if (!objectTemplate)
        return false;
    std::string name = objectTemplate->getName();
    if (!(objectTemplate->getFlags() & 1))
        return false;
    const std::string& key = objectTemplate->getName();
    const unsigned int bucket = saved.bucketOf(key);
    if (saved.exists(key, bucket))
        return false;
    saved.insert(key, std::string(), bucket);
    io::File file;
    if (file.open("Objects/Assembly/" + objectTemplate->getName() + "/Temporary.txt",
                  static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0) != true)
        return false;
    saveVehiclesTemplateHierarchy(file.getStream(), objectTemplate, saved);
    return true;
}

// ELF 0x0832CB90 writes before traversing non-separate child templates.
void ObjectTemplateAdm::saveTemplateHierarchy(io::IStream* stream,
    const world::IObjectTemplate* objectTemplate, StringHash<std::string>& saved)
{
    if (!(objectTemplate->getFlags() & 0x10))
    {
        std::ostringstream out;
        out << "\n\nrem *** " << static_cast<const void*>(objectTemplate) << " ***\n";
        std::string text = out.str();
        stream->write(text.c_str(), static_cast<unsigned int>(text.size()));
        makeConsoleScript(objectTemplate, stream);
    }
    std::string name;
    auto* bundle = static_cast<world::IBundleTemplate*>(objectTemplate->queryInterface(world::IID_IBundleTemplate));
    if (bundle)
    {
        for (int index = 0; !(name = bundle->getTemplate(index)).empty(); ++index)
        {
            const world::IObjectTemplate* child = getTemplateFromName(name);
            if (child && !(child->getFlags() & 1))
            {
                const std::string& key = child->getName();
                const unsigned int bucket = saved.bucketOf(key);
                if (!saved.exists(key, bucket))
                {
                    saved.insert(key, std::string(), bucket);
                    saveTemplateHierarchy(stream, child, saved);
                }
            }
        }
    }
}

// ELF 0x0832CFE0 repeats class-ID calls and discards the final one.
int ObjectTemplateAdm::getTemplateCategory(const world::IObjectTemplate* objectTemplate)
{
    if (objectTemplate->getClassID() == 0x9481) return 1;
    if (objectTemplate->getClassID() == 0x9478) return 1;
    if (objectTemplate->getClassID() == 0x9476) return 1;
    if (objectTemplate->getClassID() == 0x9474) return 0;
    if (objectTemplate->getClassID() == 0x9484) return 0;
    if (objectTemplate->getClassID() == 0x9485) return 0;
    if (objectTemplate->getClassID() == 0x9486) return 0;
    if (objectTemplate->getClassID() == 0x9483) return 1;
    objectTemplate->getClassID();
    return 0;
}

// ELF 0x0832D0B0 selects a stream per template and shares the visited-name table.
void ObjectTemplateAdm::saveTemplateHierarchy2(io::IStream* objects, io::IStream* physics,
    io::IStream* weapons, const world::IObjectTemplate* objectTemplate, StringHash<std::string>& saved)
{
    const int category = getTemplateCategory(objectTemplate);
    if (!(objectTemplate->getFlags() & 0x10))
    {
        std::ostringstream out;
        out << "\n\nrem *** " << static_cast<const void*>(objectTemplate) << " ***\n";
        std::string text = out.str();
        io::IStream* stream = category == 0 ? objects : category == 1 ? physics : weapons;
        stream->write(text.c_str(), static_cast<unsigned int>(text.size()));
        makeConsoleScript(objectTemplate, stream);
    }
    std::string name;
    auto* bundle = static_cast<world::IBundleTemplate*>(objectTemplate->queryInterface(world::IID_IBundleTemplate));
    if (bundle)
    {
        for (int index = 0; !(name = bundle->getTemplate(index)).empty(); ++index)
        {
            const world::IObjectTemplate* child = getTemplateFromName(name);
            if (child && !(child->getFlags() & 1))
            {
                const std::string& key = child->getName();
                const unsigned int bucket = saved.bucketOf(key);
                if (!saved.exists(key, bucket))
                {
                    saved.insert(key, std::string(), bucket);
                    saveTemplateHierarchy2(objects, physics, weapons, child, saved);
                }
            }
        }
    }
}

// ELF 0x0832D5B0 resolves each child name but deliberately does not recurse or update saved.
void ObjectTemplateAdm::saveVehiclesTemplateHierarchy(io::IStream* stream,
    const world::IObjectTemplate* objectTemplate, StringHash<std::string>&)
{
    if (!(objectTemplate->getFlags() & 0x10))
    {
        std::ostringstream out;
        out << "rem\nrem *** " << static_cast<const void*>(objectTemplate) << " ***\nrem\n";
        std::string text = out.str();
        stream->write(text.c_str(), static_cast<unsigned int>(text.size()));
        makeConsoleScript(objectTemplate, stream);
    }
    std::string name;
    auto* bundle = static_cast<world::IBundleTemplate*>(objectTemplate->queryInterface(world::IID_IBundleTemplate));
    if (bundle)
        for (int index = 0; !(name = bundle->getTemplate(index)).empty(); ++index)
            getTemplateFromName(name);
}

// ELF 0x0832D920 ignores its second argument.
bool ObjectTemplateAdm::saveTemplateToFile(const std::string& templateName, const std::string&)
{
    StringHash<std::string> saved;
    const world::IObjectTemplate* objectTemplate = world::objectTemplateManager->getTemplate(templateName);
    if (!objectTemplate)
        return false;
    std::string name = objectTemplate->getName();
    std::string path = "SavedObjects";
    path += "/";
    path += name;
    path += "/";
    if (!(objectTemplate->getFlags() & 1))
        return false;
    const std::string& key = objectTemplate->getName();
    const unsigned int bucket = saved.bucketOf(key);
    if (saved.exists(key, bucket))
        return false;
    saved.insert(key, std::string(), bucket);
    io::File objects, physics, weapons;
    if (objects.open(path + "Objects.con", static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0) != true)
        return false;
    if (physics.open(path + "Physics.con", static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0) != true)
        return false;
    if (weapons.open(path + "Weapons.con", static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0) != true)
        return false;
    io::IStream* weaponsStream = weapons.getStream();
    io::IStream* physicsStream = physics.getStream();
    io::IStream* objectsStream = objects.getStream();
    saveTemplateHierarchy2(objectsStream, physicsStream, weaponsStream, objectTemplate, saved);
    objects.close();
    physics.close();
    weapons.close();
    return true;
}

// ELF 0x0832E2D0 selects player-control templates by interface.
std::string ObjectTemplateAdm::listAllVehicles()
{
    std::string result;
    const auto& templates = *world::objectTemplateManager->world::ObjectTemplateManager::getGlobalTemplateList();
    for (auto it = templates.begin(); it != templates.end(); ++it)
        if (*it && (*it)->queryInterface(world::IID_IPlayerControlObjectTemplate))
        {
            result += (*it)->getName();
            result += "\n";
        }
    return result;
}

// ELF 0x0832E390.
Vec3 ObjectTemplateAdm::setObjectToGround(world::IObject* object)
{
    if (!object)
        return Vec3{0.0f, 0.0f, 0.0f};
    Vec3 position = object->getAbsolutePosition();
    Vec3 unused = {0.0f, 0.0f, 0.0f}, up = {0.0f, 1.0f, 0.0f};
    return position;
}

// ELF 0x0832E410.
Vec3 ObjectTemplateAdm::getGroundPos(const Vec3& position)
{
    return position;
}

// ELF 0x0832FC60 saves templates first despite the argument order.
bool ObjectTemplateAdm::saveAllTemplatesAndObjects(const std::string& objects, const std::string& templates)
{
    return saveAllTemplates(templates) && saveAllObjects(objects, false, false, false);
}

// ELF 0x0832FCC0 discards run's result and reports true after clearing the active cursor.
bool ObjectTemplateAdm::loadAllObjects(const std::string& file, const std::string& path)
{
    deleteAllObjects();
    io::mainConsole->run(path + file, "", "", "", "", "", "", "", "", io::Console::ignoredString_);
    world::objectManager->setActiveObject(0);
    return true;
}

// ELF 0x0832FFD0.
bool ObjectTemplateAdm::loadAllTemplates(const std::string& file, const std::string& path)
{
    deleteAllTemplates();
    io::mainConsole->run(path + file, "", "", "", "", "", "", "", "", io::Console::ignoredString_);
    world::objectTemplateManager->setActiveObjectTemplate(0);
    return true;
}

// ELF 0x083302E0.
bool ObjectTemplateAdm::loadAllTemplatesAndObjects(const std::string& objects, const std::string& objectPath,
    const std::string& templates, const std::string& templatePath)
{
    return loadAllTemplates(templates, templatePath) && loadAllObjects(objects, objectPath);
}

// ELF 0x08330570 clears the memory stream once, then accumulates scripts as it iterates.
void ObjectTemplateAdm::updateTemplate(const world::IObjectTemplate* objectTemplate)
{
    Vec3 unused[4] = {};
    if (objectTemplate)
    {
        initMemStream();
        const auto& objects = world::objectManager->getAllObjectsFromGrid();
        for (auto it = objects.begin(); it != objects.end(); ++it)
            if (it->second->getTemplate() == objectTemplate)
            {
                makeConsoleScript(it->second, m_memStream);
                io::mainConsole->executeLine(getAsString(m_memStream), io::Console::ignoredString_,
                                             false, false, false, false, false);
            }
        activateObject(0, false);
    }
}

// ELF 0x083306C0 does not initialize or clear the memory stream, and selects parented objects.
void ObjectTemplateAdm::updateAllTemplates()
{
    Vec3 unused[4] = {};
    const auto& objects = world::objectManager->getAllObjectsFromGrid();
    for (auto it = objects.begin(); it != objects.end(); ++it)
        if (it->second->getTemplate() && it->second->getParent())
        {
            makeConsoleScript(it->second, m_memStream);
            io::mainConsole->executeLine(getAsString(m_memStream), io::Console::ignoredString_,
                                         false, false, false, false, false);
        }
    activateObject(0, false);
}

// ELF 0x08330D60 clears names only, retaining hidden flags and the active cursor.
void ObjectTemplateAdm::deleteAllLayers()
{
    for (int i = 0; i < 128; ++i)
        m_layers[i].name.erase();
}

// ELF 0x08330DB0 includes empty names in the case-sensitive search.
int ObjectTemplateAdm::getLayerId(const std::string& name)
{
    for (int i = 0; i < 128; ++i)
        if (m_layers[i].name == name)
            return i;
    return -1;
}

// ELF 0x08330E40 leaves the output unchanged on an invalid index.
bool ObjectTemplateAdm::getLayerName(int id, std::string& name)
{
    if (static_cast<unsigned int>(id) >= 128)
        return false;
    name = m_layers[id].name;
    return true;
}

// ELF 0x08330E80 accepts the empty name when an empty slot exists.
void ObjectTemplateAdm::setActiveLayer(const std::string& name)
{
    int id = getLayerId(name);
    if (id >= 0)
    {
        mActiveLayer = name;
        mActiveLayerId = id;
    }
}

// ELF 0x08330ED0 refuses empty slots.
void ObjectTemplateAdm::setActiveLayerId(int id)
{
    if (static_cast<unsigned int>(id) < 128 && !m_layers[id].name.empty())
    {
        mActiveLayer = m_layers[id].name;
        mActiveLayerId = id;
    }
}

// ELF 0x08330F20 emits one line per named slot.
std::string ObjectTemplateAdm::listLayers()
{
    std::string result;
    for (unsigned int i = 0; i < 128; ++i)
    {
        std::ostringstream out;
        if (!m_layers[i].name.empty())
        {
            out << i << ' ' << m_layers[i].name << (m_layers[i].hidden ? " is hidden " : " ")
                << (static_cast<int>(i) == mActiveLayerId ? "is active" : "") << std::endl;
            result += out.str();
        }
    }
    return result;
}

// ELF 0x08331220 permits a duplicate of slot zero and attempts to create empty names.
void ObjectTemplateAdm::createNewLayer(const std::string& name)
{
    if (getLayerId(name) < 1)
        for (int i = 0; i < 128; ++i)
            if (m_layers[i].name.empty())
            {
                m_layers[i].name = name;
                m_layers[i].hidden = false;
                setActiveLayerId(i);
                return;
            }
}

// ELF 0x08331290 protects index zero and retains the hidden flag/cursor.
void ObjectTemplateAdm::removeLayer(const std::string& name)
{
    int id = getLayerId(name);
    if (id > 0)
        m_layers[id].name.erase();
}

// ELF 0x083312E0 looks up its second argument.
void ObjectTemplateAdm::renameLayer(const std::string& name, const std::string& existing)
{
    int id = getLayerId(existing);
    if (id > 0)
        m_layers[id].name = name;
}

// ELF 0x08331330.
void ObjectTemplateAdm::hideLayer(const std::string& name)
{
    int id = getLayerId(name);
    if (id >= 0)
        m_layers[id].hidden = true;
}

// ELF 0x08331360.
void ObjectTemplateAdm::showLayer(const std::string& name)
{
    int id = getLayerId(name);
    if (id >= 0)
        m_layers[id].hidden = false;
}

// ELF 0x08331390 wraps before the current index and includes hidden layers.
void ObjectTemplateAdm::activateNextLayer()
{
    for (int i = mActiveLayerId + 1; i < 128; ++i)
        if (!m_layers[i].name.empty())
        {
            setActiveLayerId(i);
            return;
        }
    for (int i = 0; i < mActiveLayerId; ++i)
        if (!m_layers[i].name.empty())
        {
            setActiveLayerId(i);
            return;
        }
}

// ELF 0x08331400.
bool ObjectTemplateAdm::isLayerHidden(int id)
{
    return static_cast<unsigned int>(id) < 128 ? m_layers[id].hidden : false;
}

// ELF 0x08331C50.
void ObjectTemplateAdm::quickReloadTemplate(const world::IObjectTemplate*)
{
    Debug(DebugTypeError, "Scene/Object/ToolObject/ObjectTemplateAdm.cpp", 1696, "") << "Tool removed";
}

// ELF 0x08331D40.
void ObjectTemplateAdm::quickReloadActiveTemplate(const world::IObjectTemplate*)
{
    Debug(DebugTypeError, "Scene/Object/ToolObject/ObjectTemplateAdm.cpp", 1702, "") << "Tool removed";
}

// ELF 0x08332080 is an empty shipped body.
void ObjectTemplateAdm::saveAllEffects()
{
}

// ELF 0x08332440 walks until the first empty child name, with no cycle suppression.
void ObjectTemplateAdm::saveTreeStructure(io::IStream* stream,
    const world::IObjectTemplate* objectTemplate, int depth)
{
    std::ostringstream out;
    for (int i = depth * 4; i > 0; --i)
        out << " ";
    out << world::objectTemplateManager->getClassNameFromTemplateClassID(objectTemplate->getClassID())
        << " : " << static_cast<const void*>(objectTemplate) << "\n";
    std::string text = out.str();
    stream->write(text.c_str(), static_cast<unsigned int>(text.size()));
    auto* bundle = static_cast<world::IBundleTemplate*>(objectTemplate->queryInterface(world::IID_IBundleTemplate));
    std::string name;
    if (bundle)
        for (int index = 0; !(name = bundle->getTemplate(index)).empty(); ++index)
        {
            const world::IObjectTemplate* child = getTemplateFromName(name);
            if (child)
                saveTreeStructure(stream, child, depth + 1);
        }
}

// ELF 0x083327F0 and BF2.exe 0x732140 return a full-width 0 or 1;
// ConsoleClass206 stores EAX as int (ELF 0x088146D0, BF2.exe 0x719DF4).
int ObjectTemplateAdm::saveTemplateTreeStructure(const std::string& templateName, const std::string& path)
{
    const world::IObjectTemplate* objectTemplate = world::objectTemplateManager->getTemplate(templateName);
    if (!objectTemplate)
        return 0;
    io::File file;
    if (!file.open(path, static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0))
        return 0;
    saveTreeStructure(file.getStream(), objectTemplate, 0);
    return 1;
}

// [PLATFORM] BF2.exe 0x00734970 / dedicated PE 0x006F3D80 enumerate with Win32.
// ELF 0x08333090 returns zero without touching its arguments.
// Dot-prefixed directories are skipped; the Windows search handles remain unclosed as shipped.
int ObjectTemplateAdm::addArchiveFiles(const std::string& folder,
                                      std::vector<std::string>& files, bool recursive)
{
#if defined(_WIN32)
    std::string filename;
    WIN32_FIND_DATAA data;
    const HANDLE search = FindFirstFileA((folder + "*").c_str(), &data);
    if (search != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            {
                if (data.cFileName[0] != '.' && recursive)
                    addArchiveFiles(folder + data.cFileName + "/", files, true);
            }
            else
            {
                filename = data.cFileName;
                files.push_back(folder + filename);
            }
        } while (FindNextFileA(search, &data));
    }
    return static_cast<int>(files.size());
#elif !DEDICATED
    // [CHOSEN, not recovered] POSIX clients have no retail counterpart. Follow
    // the PE's depth-first traversal in enumeration order, skipping dot directories
    // but retaining dot files. Close POSIX directory handles after enumeration.
    DIR* const directory = opendir(folder.c_str());
    if (directory)
    {
        while (dirent* entry = readdir(directory))
        {
            const std::string path = folder + entry->d_name;
            struct stat info;
            if (stat(path.c_str(), &info) != 0)
                continue;
            if (S_ISDIR(info.st_mode))
            {
                if (entry->d_name[0] != '.' && recursive)
                    addArchiveFiles(path + "/", files, true);
            }
            else
                files.push_back(path);
        }
        closedir(directory);
    }
    return static_cast<int>(files.size());
#else
    return 0;
#endif
}

// ELF 0x08329BD0..0x08329D06: object and template classification used by persistence.
bool isSpawnPoint(world::IObject* object)
{
    return object && object->queryInterface(IID_ISpawnPoint);
}

bool isControlPoint(world::IObject* object)
{
    return object && object->getTemplate() && object->getTemplate()->getClassID() == world::CID_ControlPointTemplate;
}

bool isObjectSpawner(world::IObject* object)
{
    return object && object->getTemplate() && object->getTemplate()->getClassID() == world::CID_ObjectSpawnerTemplate;
}

bool isSpawnPointTemplate(const world::IObjectTemplate* objectTemplate)
{
    return objectTemplate && objectTemplate->getClassID() == CID_SpawnPointTemplate;
}

bool isControlPointTemplate(const world::IObjectTemplate* objectTemplate)
{
    return objectTemplate && objectTemplate->getClassID() == world::CID_ControlPointTemplate;
}

bool isObjectSpawnerTemplate(const world::IObjectTemplate* objectTemplate)
{
    return objectTemplate && objectTemplate->getClassID() == world::CID_ObjectSpawnerTemplate;
}

// ELF 0x0832E000 marks every encountered name before testing the requested template classes.
bool ObjectTemplateAdm::saveAllSpawnTemplates(const std::string& path, bool spawnPoints,
                                              bool objectSpawners, bool controlPoints)
{
    StringHash<std::string> saved;
    std::string filename;
    filename += path;
    io::File file;
    if (!file.open(filename, static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0))
        return false;
    const auto& templates = *world::objectTemplateManager->world::ObjectTemplateManager::getGlobalTemplateList();
    for (auto it = templates.begin(); it != templates.end(); ++it)
    {
        const world::IObjectTemplate* objectTemplate = *it;
        const std::string& key = objectTemplate->getName();
        const unsigned int bucket = saved.bucketOf(key);
        if (!saved.exists(key, bucket))
        {
            saved.insert(key, std::string(), bucket);
            if ((spawnPoints && isSpawnPointTemplate(objectTemplate)) ||
                (objectSpawners && isObjectSpawnerTemplate(objectTemplate)) ||
                (controlPoints && isControlPointTemplate(objectTemplate)))
                saveTemplateHierarchy(file.getStream(), objectTemplate, saved);
        }
    }
    return true;
}

// ELF 0x0832E440 writes separate templates before opening the requested manifest.
bool ObjectTemplateAdm::saveAllTemplates(const std::string& path)
{
    StringHash<std::string> saved;
    std::ostringstream separate;
    separate << "rem\nrem *** Templates in separate files ***\nrem\n";
    const auto& templates = *world::objectTemplateManager->world::ObjectTemplateManager::getGlobalTemplateList();
    for (auto it = templates.begin(); it != templates.end(); ++it)
    {
        const world::IObjectTemplate* objectTemplate = *it;
        if (objectTemplate && (objectTemplate->getFlags() & 1))
        {
            const std::string& key = objectTemplate->getName();
            const unsigned int bucket = saved.bucketOf(key);
            if (!saved.exists(key, bucket))
            {
                saved.insert(key, std::string(), bucket);
                io::File file;
                if (file.open("object/" + objectTemplate->getName() + ".con",
                              static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0) == true)
                {
                    saveTemplateHierarchy(file.getStream(), objectTemplate, saved);
                    separate << "run object/" << objectTemplate->getName() + ".con" << std::endl;
                }
            }
        }
    }
    io::File file;
    if (!file.open(path, static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0))
        return false;
    file.write(separate.str());
    for (auto it = templates.begin(); it != templates.end(); ++it)
    {
        const world::IObjectTemplate* objectTemplate = *it;
        if (objectTemplate)
        {
            const std::string& key = objectTemplate->getName();
            const unsigned int bucket = saved.bucketOf(key);
            if (!saved.exists(key, bucket))
            {
                saved.insert(key, std::string(), bucket);
                if (!(objectTemplate->getFlags() & 0x10))
                {
                    std::ostringstream out;
                    out << "rem\nrem *** " << static_cast<const void*>(objectTemplate) << " ***\nrem\n";
                    file.write(out.str());
                    makeConsoleScript(objectTemplate, file.getStream());
                }
            }
        }
    }
    return true;
}

// ELF 0x0832EE50 destroys same-template neighbours before opening the output, then makes
// two serialization passes. The second additionally filters player-control objects.
bool ObjectTemplateAdm::saveAllObjects(const std::string& path, bool spawnPoints,
                                       bool objectSpawners, bool controlPoints)
{
    const auto& initialObjects = world::objectManager->getAllObjectsFromGrid();
    for (auto it = initialObjects.begin(); it != initialObjects.end(); ++it)
    {
        world::IObject* object = it->second;
        auto otherIt = it;
        ++otherIt;
        for (; otherIt != initialObjects.end(); ++otherIt)
        {
            world::IObject* other = otherIt->second;
            if (object != other && object->getTemplate() == other->getTemplate())
            {
                const Mat4& first = object->getAbsoluteTransformation();
                const Mat4& second = other->getAbsoluteTransformation();
                // The x87 stores the vector but retains the differences for the norm.
                // [CHOSEN, not recovered] Real follows the shared policy: binary32 on clients except MSVC x86.
                const bf2x87::Real x = static_cast<bf2x87::Real>(first.m[12]) - second.m[12];
                const bf2x87::Real y = static_cast<bf2x87::Real>(first.m[13]) - second.m[13];
                const bf2x87::Real z = static_cast<bf2x87::Real>(first.m[14]) - second.m[14];
                const Vec3 delta = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
                (void)delta;
                if ((x * x + y * y) + z * z < 0.09f)
                    other->destroy(true);
            }
        }
    }
    world::objectManager->destroyObjects();
    std::string filename;
    filename += path;
    io::File file;
    if (!file.open(filename, static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0))
        return false;
    const auto& objects = world::objectManager->getAllObjectsFromGrid();
    for (auto it = objects.begin(); it != objects.end(); ++it)
    {
        world::IObject* object = it->second;
        std::string name = object->getTemplate()->getName();
        if (object && (object->getFlags() & 0x20000) &&
            spawnPoints == isSpawnPoint(object) && objectSpawners == isObjectSpawner(object) &&
            controlPoints == isControlPoint(object) && !object->getParent() &&
            !object->queryInterface(0xc367))
        {
            std::ostringstream out;
            const std::string& objectName = object->getName();
            out << "rem\nrem *** " << objectName << " ***\nrem\n";
            file.write(out);
            makeConsoleScript(object, file.getStream());
        }
    }
    const auto& objectsAgain = world::objectManager->getAllObjectsFromGrid();
    for (auto it = objectsAgain.begin(); it != objectsAgain.end(); ++it)
    {
        world::IObject* object = it->second;
        std::string name = object->getTemplate()->getName();
        if (object && (object->getFlags() & 0x20000) &&
            spawnPoints == isSpawnPoint(object) && objectSpawners == isObjectSpawner(object) &&
            controlPoints == isControlPoint(object) && !object->getParent() &&
            !object->queryInterface(0xc367) && (m_flag1 || !object->queryInterface(0xc4c5)))
        {
            std::ostringstream out;
            const std::string& objectName = object->getName();
            out << "rem\nrem *** " << objectName << " ***\nrem\n";
            file.write(out);
            makeConsoleScript(object, file.getStream());
        }
    }
    return true;
}

// ELF 0x0832F740 ignores each writer's result.
bool ObjectTemplateAdm::saveAllSpawners()
{
    saveAllObjects("temp/SoldierSpawns.con", true, false, false);
    saveAllObjects("temp/ObjectSpawns.con", false, true, false);
    saveAllObjects("temp/ControlPoints.con", false, false, true);
    saveAllSpawnTemplates("temp/SoldierSpawnTemplates.con", true, false, false);
    saveAllSpawnTemplates("temp/ObjectSpawnTemplates.con", false, true, false);
    saveAllSpawnTemplates("temp/ControlPointTemplates.con", false, false, true);
    return true;
}

// ELF 0x0832F9C0 pairs each selected object file with its template file.
void ObjectTemplateAdm::saveSpawners(bool spawnPoints, bool objectSpawners, bool controlPoints)
{
    if (spawnPoints)
    {
        saveAllObjects("temp/SoldierSpawns.con", true, false, false);
        saveAllSpawnTemplates("temp/SoldierSpawnTemplates.con", true, false, false);
    }
    if (objectSpawners)
    {
        saveAllObjects("temp/ObjectSpawns.con", false, true, false);
        saveAllSpawnTemplates("temp/ObjectSpawnTemplates.con", false, true, false);
    }
    if (controlPoints)
    {
        saveAllObjects("temp/ControlPoints.con", false, false, true);
        saveAllSpawnTemplates("temp/ControlPointTemplates.con", false, false, true);
    }
}

// BF2.exe 0x007345F0; dedicated PE 0x006F39E0; ELF 0x0832BE60.
// Collects unique object, geometry and network-policy script paths in that order.
// The dedicated images deliberately dispatch the geometry pass through a null receiver.
bool ObjectTemplateAdm::saveAllUsedTemplates(const std::string& path) const
{
    io::File file;
    if (!file.open(path, static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0))
        return false;
    auto* objectTemplates = world::objectTemplateManager;
    std::vector<const world::IObjectTemplate*> templates;
    templates.reserve(2000);
    objectTemplates->getAllUsedTemplates(templates);
    std::vector<std::string> paths;
    for (auto it = templates.begin(); it != templates.end(); ++it)
    {
        const std::string& filename = objectTemplates->getWorkingFolderAndFile((*it)->getName());
        if (!filename.empty() && compareIgnoreCase(std::string("objects/"), filename, 8) == 0)
        {
            auto found = paths.begin();
            for (; found != paths.end(); ++found)
                if (equalsIgnoreCase(*found, filename))
                    break;
            if (found == paths.end())
                paths.push_back(filename);
        }
    }
    // PE 0x006F3AFB/ELF 0x0832BF4F use literal zero; the client loads its manager global.
#if DEDICATED
    // The initial vptr load itself faults in both dedicated images.
    (void)*static_cast<void* volatile*>(nullptr);
#else
    geom::IGeometryTemplateManager* geometry =
        static_cast<geom::IGeometryTemplateManager*>(g_geometryTemplateManager);
    const auto& geometryTemplates = geometry->slot_0x2C();
    for (auto it = geometryTemplates.begin(); it != geometryTemplates.end(); ++it)
    {
        if (!*it)
            continue;
        const std::string& filename = static_cast<geom::IGeometryTemplateManager*>(
            g_geometryTemplateManager)->slot_0x30(*it);
        if (!filename.empty() && compareIgnoreCase(std::string("objects/"), filename, 8) == 0)
        {
            auto found = paths.begin();
            for (; found != paths.end(); ++found)
                if (equalsIgnoreCase(*found, filename))
                    break;
            if (found == paths.end())
                paths.push_back(filename);
        }
    }
#endif
    const auto& usedInfos = static_cast<io::INetworkableInfoManager*>(
        io::networkableInfoManager)->getAllUsedTemplates();
    for (auto it = usedInfos.begin(); it != usedInfos.end(); ++it)
    {
        if (!*it)
            continue;
        const std::string& filename = static_cast<io::INetworkableInfoManager*>(
            io::networkableInfoManager)->getWorkingFolderAndFile((*it)->getName());
        if (!filename.empty() && compareIgnoreCase(std::string("objects/"), filename, 8) == 0)
        {
            auto found = paths.begin();
            for (; found != paths.end(); ++found)
                if (equalsIgnoreCase(*found, filename))
                    break;
            if (found == paths.end())
                paths.push_back(filename);
        }
    }
    for (auto it = paths.begin(); it != paths.end(); ++it)
    {
        addFile(*it, file);
        auto separator = it->rfind('\\');
        if (separator == std::string::npos)
            separator = it->rfind('/');
        // Both PEs and the ELF construct and discard this substring.
        std::string directory = it->substr(0, separator + 1);
    }
    file.write(std::string("console.workingPath \"\"") + "\r\n");
    return true;
}

// ELF 0x083309C0; 0x08330BA0 deliberately substitutes a null receiver on the child-geometry arm.
Mat4 ObjectTemplateAdm::getMoveObjectToCameraMatrix(world::IObject* object)
{
    Mat4 camera = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    Mat4 result = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    Vec3 position = {camera.m[12], camera.m[13], camera.m[14]};
    Vec3 forward = {camera.m[8], camera.m[9], camera.m[10]};
    if (!object->queryComponent(geom::IID_IGeometry, geom::IID_IGeometry))
    {
        world::IObject* face = static_cast<world::IObject*>(object->queryInterface(world::IID_IObject));
        if (face && face->getChild() && world::object_detail::LayoutAccess::geometry(face))
            object = 0;
    }
    const bf2x87::Real distance = static_cast<bf2x87::Real>(object->getVisualBoundingRadius()) * 3.0f;
    forward.x = static_cast<float>(forward.x * distance);
    forward.y = static_cast<float>(forward.y * distance);
    forward.z = static_cast<float>(forward.z * distance);
    result = Mat4{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    result.m[12] = forward.x + position.x;
    result.m[13] = forward.y + position.y;
    result.m[14] = forward.z + position.z;
    return result;
}

// [TEMP] [CHOSEN, not recovered] ELF 0x08332090 requires IFlatArchive after openArchive.
// ELF 0x08488580 and the 0x083320F9 caller prove openArchive(string const&, bool), whereas
// the current FileManager declaration has an additional int parameter.
// [RETIRE-WHEN: tool-flat-archive] Establish its complete inherited interface and reproduce
// file enumeration, reads, write counts and the original buffer ownership before removing this stop.
int ObjectTemplateAdm::restoreFolderFromArchive(const std::string&)
{
    std::fprintf(stderr, "[FRONTIER] dice::hfe::tool::ObjectTemplateAdm::restoreFolderFromArchive: IFlatArchive\n");
    std::fflush(stderr);
    std::abort();
}

// [TEMP] [CHOSEN, not recovered] BF2.exe 0x00734B70 / dedicated PE 0x006F3FB0 and
// ELF 0x083328A0 require IFlatArchive on the write arm. Only the ELF's enumeration
// always returns zero; Win32 enumeration can reach the stop below with real files.
// [RETIRE-WHEN: tool-flat-archive-write] Recover IFlatArchive metadata/compression methods and
// the original allocation ownership, then restore the whole writer and validate archive output.
int ObjectTemplateAdm::saveFolderToArchive(const std::string& folder, bool recursive, bool compress)
{
    std::vector<std::string> files;
    std::string archiveName = folder + ".rfa";
    std::string filename;
    io::FileInfo info;
    void* buffer = 0;
    unsigned int capacity = 0;
    int count = 0;
    if (addArchiveFiles(folder + "/", files, recursive) < 1)
        return 0;
    (void)archiveName;
    (void)filename;
    (void)buffer;
    (void)capacity;
    (void)count;
    (void)compress;
    std::fprintf(stderr, "[FRONTIER] dice::hfe::tool::ObjectTemplateAdm::saveFolderToArchive: IFlatArchive writer\n");
    std::fflush(stderr);
    std::abort();
}

// ELF 0x08331E30 / BF2.exe 0x007331F0: the geometry lookup's result is discarded;
// flag 2 is set even when show is false, and the administrator's flag byte is untouched.
bool ObjectTemplateAdm::setShowEntryPoints(bool show)
{
    const auto& objects = world::objectManager->getAllRegisteredObjects();
    for (auto it = objects.begin(); it != objects.end(); ++it)
    {
        world::IObject* object = it->second;
        auto* entry = static_cast<world::IEntryPointObject*>(object->queryInterface(world::IID_IEntryPointObject));
        if (entry)
        {
            auto* face = static_cast<world::IObject*>(entry->queryInterface(world::IID_IObject));
            const float radius = static_cast<const world::EntryPointTemplate*>(face->getTemplate())->m_entryRadius;
#if !defined(_MSC_VER) || defined(BF2X87_CLIENT_FLOAT)
            const float expansion = bf2x87::store(bf2x87::sub(
                bf2x87::add(bf2x87::wide(radius), bf2x87::wide(radius)), bf2x87::wide(0.6f)));
#else
            const float expansion = static_cast<float>((static_cast<long double>(radius) + radius) - 0.6f);
#endif
            std::string geometryName = "dummySphere";
            world::setGeometry(static_cast<world::IObject*>(entry->queryInterface(world::IID_IObject)), geometryName);
            auto* scaleable = static_cast<geom::IScaleable*>(object->queryComponent(geom::IID_IGeometry, geom::IID_IScaleable));
            if (scaleable)
            {
                const Vec3 scale = scaleable->getScale();
#if !defined(_MSC_VER)
                // ELF 0x08331F56..0x08331FB8: FSTS leaves the expanded axes and ratios
                // unrounded on the x87 stack through division and the 0.05f selection.
                const auto expandedX = bf2x87::add(bf2x87::wide(expansion), bf2x87::wide(scale.x));
                const auto expandedY = bf2x87::add(bf2x87::wide(expansion), bf2x87::wide(scale.y));
                const auto expandedZ = bf2x87::add(bf2x87::wide(expansion), bf2x87::wide(scale.z));
                // Retain the discarded stores' floating-point exceptions without reloading them.
                bf2x87::store(expandedX);
                auto x = bf2x87::div(expandedX, bf2x87::wide(scale.x));
                bf2x87::store(expandedY);
                auto y = bf2x87::div(expandedY, bf2x87::wide(scale.y));
                bf2x87::store(expandedZ);
                auto z = bf2x87::div(expandedZ, bf2x87::wide(scale.z));
                if (x < bf2x87::wide(0.05f)) x = bf2x87::wide(0.05f);
                if (y < bf2x87::wide(0.05f)) y = bf2x87::wide(0.05f);
                if (z < bf2x87::wide(0.05f)) z = bf2x87::wide(0.05f);
                Vec3 factors = {bf2x87::store(x), bf2x87::store(y), bf2x87::store(z)};
#else
                const Vec3 expanded = {expansion + scale.x, expansion + scale.y, expansion + scale.z};
                Vec3 factors = {expanded.x / scale.x, expanded.y / scale.y, expanded.z / scale.z};
                if (factors.x < 0.05f) factors.x = 0.05f;
                if (factors.y < 0.05f) factors.y = 0.05f;
                // BF2.exe 0x733317..0x733324: like the other two axes, only a ratio below 0.05 is
                // replaced; an unordered ratio stays (ELF 0x08331FAA fcmovbe selects the ratio too).
                if (factors.z < 0.05f) factors.z = 0.05f;
#endif
                const Vec3& current = scaleable->getScale();
#if !defined(_MSC_VER)
                const Vec3 resized = {
                    bf2x87::store(bf2x87::mul(bf2x87::wide(factors.x), bf2x87::wide(current.x))),
                    bf2x87::store(bf2x87::mul(bf2x87::wide(factors.y), bf2x87::wide(current.y))),
                    bf2x87::store(bf2x87::mul(bf2x87::wide(factors.z), bf2x87::wide(current.z)))};
#else
                const Vec3 resized = {factors.x * current.x, factors.y * current.y, factors.z * current.z};
#endif
                scaleable->setScale(resized);
            }
            world::getGeometry(static_cast<world::IObject*>(entry->queryInterface(world::IID_IObject)), 0);
            static_cast<world::IObject*>(entry->queryInterface(world::IID_IObject))->updateFlags(2, 0);
        }
    }
    return show;
}

} // namespace tool
} // namespace hfe
} // namespace dice
