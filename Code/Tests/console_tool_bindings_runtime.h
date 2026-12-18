// [TEMP] [CHOSEN, not recovered] Content-free console dispatch checks. File streams and game
// receivers model only the operations observed here; no application, audio device or socket starts.
#ifndef BF2_TEST_CONSOLE_TOOL_BINDINGS_RUNTIME_H
#define BF2_TEST_CONSOLE_TOOL_BINDINGS_RUNTIME_H
#include "../BF2/Core/ClassManager.h"
#include "../BF2/Core/ConsoleObjectMacro.h"
#include "../BF2/Core/Debug.h"
#include "../BF2/Core/EventManager.h"
#include "../BF2/Core/SettingsRepostitory.h"
#include "../BF2/Scene/Object/ToolObject/ObjectTemplateAdm.h"
#include "../BF2/Scene/Object/ObjectTemplateUtil.h"
#include "../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../BF2/Scene/Object/ObjectManager.h"
#include "../BF2/Scene/Object/BinTreeCuller.h"
#include "../BF2/Scene/Object/QuadTreeCuller.h"
#include "../BF2/Game/Objects/Object.h"
#include "../BF2/Game/Objects/ObjectTemplate.h"
#include "../BF2/Game/Objects/TemplateLeaves.h"
#include "../BF2/Game/Objects/Game/EntryPoint.h"
#include "../BF2/Geom/IScaleable.h"
#include "../BF2/IO/Console/Console.h"
#include "../BF2/IO/SettingsManager.h"
#include "../BF2/IO/File/FileManager.h"
#include "../BF2/IO/Stream/MemStream.h"
#include "../BF2/Sound/BfSound.h"
#include "../BF2/Sound/NullSound.h"
#include "../BF2/IO/Input/ControlMap.h"
#include "../BF2/IO/Input/ControlMapManager.h"
#if !DEDICATED
#include "../BF2/Game/LocalProfileManager.h"
#include "../BF2/Game/Main/BF2ClientSeams.h"
#include "SwiffHostStandIn.h"
#endif
#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <cmath>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include "console_tool_allocations.h"

namespace dice { namespace hfe { extern ClassManager* classManager; extern bool* debugOn;
class BF2Engine;
extern BF2Engine* bf2Engine;
namespace io { extern IBase* controlMapManager; }
#if !DEDICATED
ConsoleObjectList& swiffHostConsoleObjects();
#endif
} }

namespace console_tool_bindings {
using namespace dice::hfe;
using namespace dice::hfe::world;
static void (*verify)(bool, const char*);
static std::vector<std::string> effects;
static ConsoleObject* row(const char* object, const char* name, unsigned occurrence = 0)
{
    for (auto* entry : mainConsoleObjects->getConsoleObjects())
        if (std::string(entry->getObjectName()) == object && std::string(entry->getFunctionName()) == name)
            if (occurrence-- == 0) return entry;
    verify(false, name); std::abort();
}
static std::string call(const char* object, const char* name, std::initializer_list<std::string> arguments = {})
{
    std::vector<std::string> args(arguments);
    return row(object, name)->execute(args.data(), static_cast<int>(args.size()));
}
struct Classes : ClassManager
{
    IObjectTemplate* nextTemplate = nullptr;
    IBase* createInstance(unsigned cid, unsigned iid, IBase* outer) override
    {
        if (cid == 0x12345)
        {
            verify(iid == IID_IObjectTemplate && !outer && nextTemplate, "load fixture template factory");
            return nextTemplate;
        }
        if (cid == io::CID_MemStream) return io::MemStream::create(iid, outer);
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        std::abort();
    }
};
struct Files : io::FileManager
{
    std::vector<std::string> writes, reads;
    std::function<void(const std::string&)> beforeRead;
    bool refuse = false;
    io::IStream* open(const std::string& path, io::FileMode mode, io::FileAccess access, unsigned flags) override
    {
        const bool writing = static_cast<int>(mode) == 0;
        (writing ? writes : reads).push_back(path);
        if (!writing && beforeRead) beforeRead(path);
        verify(static_cast<int>(access) == (writing ? 2 : 0), "tool file access");
        verify(flags == 0 || (!writing && flags == 2), "tool file flags");
        if (refuse) return nullptr;
        auto* stream = new io::MemStream;
        stream->setMaxSize(16384);
        return static_cast<io::IMemStream*>(stream);
    }
    bool fileExists(const std::string&) override { return true; }
    int findFiles(const std::string& path, bool recursive, std::list<io::FileInfo>& out) override
    {
        verify(recursive, "asset listings recurse");
        io::FileInfo file = {};
        file.name = path == "mesh/" ? "mesh/tree.mesh" : "texture/tree.dds";
        out.push_back(file); return 1;
    }
};
struct Template : ObjectTemplate
{
    int refs = 1;
    mutable unsigned scripts = 0;
    bool vehicle = false;
    std::function<void()> onRelease;
    void addRef() override { ++refs; }
    int getRef() override { return refs; }
    int release() override { if (onRelease) onRelease(); return --refs; }
    unsigned getClassID() const override { return 0x12345; }
    IObject* createObject() const override { std::abort(); }
    void* queryInterface(unsigned iid) const override
    {
        if (iid == IID_IPlayerControlObjectTemplate) return vehicle ? const_cast<Template*>(this) : nullptr;
        if (iid == io::IID_IConsoleSaveable)
            return static_cast<io::IConsoleSaveable*>(const_cast<Template*>(this));
        if (iid == IID_IBase || iid == IID_IObjectTemplate)
            return static_cast<IObjectTemplate*>(const_cast<Template*>(this));
        return nullptr;
    }
    bool makeScript(io::IStream* stream) override
    { ++scripts; const std::string text = "template-script\n"; stream->write(text.data(), text.size()); return true; }
};
struct Templates : ObjectTemplateManager
{
    using ObjectTemplateManager::getTemplate;
    std::map<std::string, Template*> named;
    std::vector<IObjectTemplate*> deleted;
    std::function<void(const IObjectTemplate*)> onSelect;
    IObjectTemplate* getTemplate(const std::string& name) const override
    { auto it = named.find(name); return it == named.end() ? ObjectTemplateManager::getTemplate(name) : it->second; }
    void setActiveObjectTemplate(const IObjectTemplate* value) override
    { if (onSelect) onSelect(value); ObjectTemplateManager::setActiveObjectTemplate(value); }
    bool deleteTemplate(IObjectTemplate* value) override { deleted.push_back(value); return true; }
};
struct Live : Object
{
    explicit Live(Template* value) : Object(value) {}
    std::vector<int> messages;
    unsigned scripts = 0;
    void setPreviewParent(IObject* value) { m_parent = value; }
    void handleMessage(TemplateMessage message, IPlayer* player, bool propagate) override
    { verify(!player && !propagate, "preview message arguments"); messages.push_back(static_cast<int>(message)); }
    bool makeScript(io::IStream* stream) override
    { ++scripts; const std::string text = "object-script\n"; stream->write(text.data(), text.size()); return true; }
};
struct Objects : ObjectManager
{
    std::map<unsigned, IObject*> grid, registered;
    unsigned drains = 0;
    std::function<void(IObject*)> onSelect;
    void setActiveObject(IObject* value) override
    { if (onSelect) onSelect(value); ObjectManager::setActiveObject(value); }
    std::map<unsigned, IObject*>& getAllObjectsFromGrid() override { return grid; }
    const std::map<unsigned, IObject*>& getAllRegisteredObjects() const override { return registered; }
    IObject* getObjectFromNameHash(const std::string& name) override
    { for (const auto& value : grid) if (value.second->getName() == name) return value.second; return nullptr; }
    void destroyObjects() override { ++drains; }
};
struct Game : ConsoleGameProbe
{
    bool available = true, answer = false;
    unsigned queries = 0, unloads = 0;
    std::vector<IObject*> deleted;
    std::function<void(IObject*)> onDestroy;
    void* queryInterface(unsigned iid) const override
    {
        auto* self = const_cast<Game*>(this); ++self->queries;
        verify(iid == IID_IGame, "unload queries IGame");
        return available ? static_cast<IGame*>(self) : nullptr;
    }
    bool unload() override { ++unloads; return answer; }
    bool destroyObject(IObject* value) override
    { if (onDestroy) onDestroy(value); deleted.push_back(value); return true; }
};
static void stops(const std::function<void()>& action, const char* diagnostic)
{
    int pipefd[2]; verify(pipe(pipefd) == 0, "frontier pipe");
    const pid_t child = fork(); verify(child >= 0, "frontier fork");
    if (!child)
    {
        struct rlimit limit = {0, 0}; setrlimit(RLIMIT_CORE, &limit);
        close(pipefd[0]); dup2(pipefd[1], STDERR_FILENO); close(pipefd[1]);
        action(); std::_Exit(0);
    }
    close(pipefd[1]); std::string output; char buffer[512]; ssize_t count;
    while ((count = read(pipefd[0], buffer, sizeof(buffer))) > 0) output.append(buffer, count);
    close(pipefd[0]); int status = 0; verify(waitpid(child, &status, 0) == child, "frontier wait");
    verify(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT && output.find(diagnostic) != std::string::npos,
           "registered command preserves named frontier and abort");
}
static void metadata()
{
    struct Row { const char* object; const char* name; int min, max; const char* result; const char* arg = ""; bool property = false; };
    const Row rows[] = {
        {"object", "deleteAll", 0, 0, "std::string"}, {"object", "list", 0, 0, "std::string"},
        {"object", "saveAll", 0, 1, "bool", "std::string"}, {"object", "loadAll", 0, 1, "bool", "std::string"},
        {"object", "setObjectToGround", 1, 1, "Vec3", "world::IObject_ptrproxy"},
        {"object", "getGroundPos", 1, 1, "Vec3", "Vec3"},
        {"objectTemplate", "info", 0, 1, "std::string", "world::IObjectTemplate_ptrproxy"},
        {"objectTemplate", "update", 0, 1, "void", "world::IObjectTemplate_ptrproxy"},
        {"objectTemplate", "updateAll", 0, 0, "void"}, {"objectTemplate", "saveAll", 0, 0, "bool"},
        {"objectTemplate", "save", 0, 1, "bool", "world::IObjectTemplate_ptrproxy"},
        {"objectTemplate", "loadAll", 0, 0, "bool"},
        {"editor", "saveAllUsedTemplates", 1, 1, "bool", "std::string"},
        {"editor", "deleteAllObjects", 0, 0, "std::string"}, {"editor", "listObjects", 0, 0, "std::string"},
        {"editor", "saveAllTemplates", 0, 0, "bool"}, {"editor", "saveAllObjects", 0, 1, "bool", "std::string"},
        {"editor", "saveAllSpawners", 0, 0, "bool"}, {"editor", "saveSpawners", 3, 3, "void", "bool"},
        {"editor", "saveAllTemplatesAndObjects", 0, 0, "bool"},
        {"editor", "loadAllObjects", 0, 1, "bool", "std::string"},
        {"editor", "loadAllTemplatesAndObjects", 0, 0, "bool"}, {"editor", "listAllVehicles", 0, 0, "std::string"},
        {"editor", "updateAllTemplates", 0, 0, "void"}, {"editor", "listTemplates", 0, 1, "std::string", "std::string"},
        {"editor", "setActiveObject", 0, 1, "world::IObject_ptrproxy", "world::IObject_ptrproxy"},
        {"editor", "setActiveObjectTemplate", 0, 1, "world::IObjectTemplate_ptrproxy", "world::IObjectTemplate_ptrproxy"},
        {"editor", "deleteTemplate", 0, 1, "void", "world::IObjectTemplate_ptrproxy"},
        {"editor", "updateTemplate", 0, 1, "void", "world::IObjectTemplate_ptrproxy"},
        {"editor", "deleteObject", 0, 1, "void", "world::IObject_ptrproxy"},
        {"editor", "printTemplateCreationScript", 0, 1, "std::string", "world::IObjectTemplate_ptrproxy"},
        {"editor", "printObjectCreationScript", 0, 1, "std::string", "world::IObject_ptrproxy"},
        {"editor", "listObjectsOfTemplate", 0, 1, "std::string", "world::IObjectTemplate_ptrproxy"},
        {"editor", "start", 0, 1, "void", "world::IObject_ptrproxy"}, {"editor", "stop", 0, 1, "void", "world::IObject_ptrproxy"},
        {"editor", "quickReloadTemplate", 1, 1, "void", "world::IObjectTemplate_ptrproxy"},
        {"editor", "quickReloadActiveTemplate", 0, 0, "void"},
        {"editor", "saveTemplateToFile", 2, 2, "bool", "std::string"}, {"editor", "saveAllEffects", 0, 0, "void"},
        {"editor", "saveFolderToArchive", 3, 3, "int", "std::string"},
        {"editor", "saveVehicles", 0, 1, "bool", "bool", true},
        {"editor", "saveTemplateTreeStructure", 2, 2, "int", "std::string"},
        {"editor", "listMeshes", 0, 0, "std::string"}, {"editor", "listTextures", 0, 0, "std::string"},
        {"editor", "deleteAllLayers", 0, 0, "void"}, {"editor", "getActiveLayer", 0, 0, "std::string"},
        {"editor", "getActiveLayerId", 0, 0, "int"}, {"editor", "listLayers", 0, 0, "std::string"},
        {"editor", "setActiveLayer", 0, 1, "void", "std::string"}, {"editor", "setActiveLayerId", 0, 1, "void", "int"},
        {"editor", "removeLayer", 0, 1, "void", "std::string"}, {"editor", "hideLayer", 0, 1, "void", "std::string"},
        {"editor", "showLayer", 0, 1, "void", "std::string"}, {"editor", "renameLayer", 1, 2, "void", "std::string"},
        {"editor", "createNewLayer", 1, 1, "void", "std::string"}, {"editor", "ShowEntryPoints", 0, 1, "bool", "bool", true}
    };
    for (const auto& expected : rows)
    {
        auto* entry = row(expected.object, expected.name);
        verify(entry->getAccess() == 2 && entry->getCategory() == 0 && !entry->isDynamic() && !entry->hasRange()
               && entry->isSetGet() == expected.property && entry->getMinNoArgs() == expected.min
               && entry->getMaxNoArgs() == expected.max && std::string(entry->getReturnType()) == expected.result,
               expected.name);
        verify(entry->isActive(), "static tool command remains available without an active object/template");
        if (expected.max) verify(std::string(entry->getArgType(0)) == expected.arg, "tool argument type");
    }
    verify(std::string(row("editor", "saveSpawners")->getArgType(1)) == "bool"
           && std::string(row("editor", "saveSpawners")->getArgType(2)) == "bool"
           && std::string(row("editor", "saveFolderToArchive")->getArgType(1)) == "bool"
           && std::string(row("editor", "saveFolderToArchive")->getArgType(2)) == "bool", "three-argument types");
    verify(std::string(row("editor", "saveTemplateToFile")->getArgType(1)) == "std::string"
           && std::string(row("editor", "saveTemplateTreeStructure")->getArgType(1)) == "std::string"
           && std::string(row("editor", "renameLayer")->getArgType(1)) == "std::string", "two-string types");
}

static unsigned listDeletes, indexDeletes;
static void registryDeletion(console_tool_allocations::Kind kind)
{
    if (kind == console_tool_allocations::List)
    {
        verify(indexDeletes == 0, "list nodes are cleared before name-index nodes");
        ++listDeletes;
        effects.push_back("clear-list");
    }
    else
    {
        verify(listDeletes == 2 && objectTemplateManager->getGlobalTemplateList()->empty(),
               "name-index clearing follows complete list clearing");
        ++indexDeletes;
        effects.push_back("clear-name");
    }
}

// ELF executors 0x0880ADC0/0x0880E8A0 select the default paths. Loaders 0x0832FFD0,
// 0x083302E0 and 0x0832FCC0 release/clear before reading and discard console-run refusal.
static void reloads(Classes* classes, Templates* templates, Objects* objects, Files* files, Game* receiver)
{
    std::vector<Template*> retired;
    unsigned nextId = 0;
    for (bool combined : {false, true})
        for (bool refuse : {false, true})
        {
            auto* first = new Template;
            auto* second = new Template;
            auto* unlisted = new Template;
            auto* live = new Live(unlisted);
            auto* other = new Live(unlisted);
            console_tool_allocations::reset();
            console_tool_allocations::recording = console_tool_allocations::Index;
            classes->nextTemplate = first; templates->createTemplate(0x12345, "first");
            classes->nextTemplate = second; templates->createTemplate(0x12345, "second");
            console_tool_allocations::recording = console_tool_allocations::None;
            classes->nextTemplate = nullptr;
            const unsigned firstId = first->getId(), secondId = second->getId();
            verify(firstId == nextId && secondId == firstId + 1, "load preserves the template ID sequence");
            nextId = secondId + 1;
            // Replace only the fixture's list nodes, labelling their allocations independently.
            templates->getGlobalTemplateList()->clear();
            console_tool_allocations::recording = console_tool_allocations::List;
            templates->getGlobalTemplateList()->push_back(second);
            templates->getGlobalTemplateList()->push_back(first);
            console_tool_allocations::recording = console_tool_allocations::None;
            templates->registerTemplateClass(0x12345, "Fixture");
            templates->setWorkingFolderAndFile("first", "objects/first.con");
            templates->named["unlisted"] = unlisted;
            objects->grid = {{9, other}, {2, live}};
            objects->setActiveObject(live);
            receiver->deleted.clear(); files->reads.clear(); files->refuse = refuse;
            effects.clear(); listDeletes = indexDeletes = 0;
            auto released = [=](const char* name) {
                verify(templates->getGlobalTemplateList()->size() == 2
                       && templates->getTemplate("FIRST") == first && templates->getTemplate("second") == second,
                       "all releases precede list and name-index clearing");
                verify(templates->getActiveObjectTemplate() == second, "selection is unchanged during release");
                effects.push_back(name);
            };
            first->onRelease = [=] { released("release-first"); };
            second->onRelease = [=] { released("release-second"); };
            console_tool_allocations::onDelete = registryDeletion;
            templates->onSelect = [](const IObjectTemplate* value) {
                verify(!value, "template load clears selection"); effects.push_back("select-template");
            };
            objects->onSelect = [](IObject* value) {
                verify(!value, "object load clears selection"); effects.push_back("select-object");
            };
            receiver->onDestroy = [=](IObject* value) {
                verify(!objects->getActiveObject(), "object selection cleared before destruction");
                effects.push_back(value == live ? "destroy-live" : value == other ? "destroy-other" : "unexpected-object");
            };
            files->beforeRead = [=](const std::string& path) {
                verify(listDeletes == 2 && indexDeletes == 2 && templates->getGlobalTemplateList()->empty()
                       && !templates->getTemplate("first") && !templates->getTemplate("SECOND"),
                       "list and name index cleared before file read");
                verify(templates->getTemplate(firstId) == first && templates->getTemplate(secondId) == second,
                       "load retains released templates in ID registry");
                if (path == "object/ObjectTemplates.con")
                    verify(templates->getActiveObjectTemplate() == second && objects->getActiveObject() == live
                           && receiver->deleted.empty(), "template read precedes selection reset and object deletion");
                else
                    verify(path == "level/Objects.con" && !templates->getActiveObjectTemplate()
                           && receiver->deleted == std::vector<IObject*>({live, other}),
                           "object read follows template selection reset and grid-order deletion");
                effects.push_back(path);
            };
            verify(call(combined ? "editor" : "objectTemplate", combined ? "loadAllTemplatesAndObjects" : "loadAll") == "1",
                   "template load commands return true even when file open is refused");
            const std::vector<std::string> prefix = {"release-second", "release-first", "clear-list", "clear-list",
                "clear-name", "clear-name", "object/ObjectTemplates.con", "select-template"};
            auto expected = prefix;
            if (combined) expected.insert(expected.end(), {"select-object", "destroy-live", "destroy-other",
                                                         "level/Objects.con", "select-object"});
            verify(effects == expected, "template and combined load release, registry, read and selection order");
            verify(files->reads == (combined ? std::vector<std::string>{"object/ObjectTemplates.con", "level/Objects.con"}
                                            : std::vector<std::string>{"object/ObjectTemplates.con"}), "default load files in order");
            verify(first->refs == 0 && second->refs == 0 && unlisted->refs == 1,
                   "only global-list templates receive one release");
            for (auto* value : retired) verify(value->refs == 0, "stale ID-only templates are not released again");
            retired.push_back(first); retired.push_back(second);
            verify(!templates->getActiveObjectTemplate() && objects->getActiveObject() == (combined ? nullptr : live),
                   "load resets only the applicable selections");
            verify(templates->getClassNameFromTemplateClassID(0x12345) == "Fixture", "load retains template classes");
            templates->named["first"] = first;
            verify(templates->getWorkingFolderAndFile("first") == "objects/first.con", "load retains provenance by ID");
            templates->named.clear(); templates->onSelect = nullptr; objects->onSelect = nullptr;
            receiver->onDestroy = nullptr; files->beforeRead = nullptr;
            first->onRelease = second->onRelease = nullptr;
            console_tool_allocations::reset();
            objects->grid.clear(); objects->setActiveObject(nullptr); receiver->deleted.clear();
        }
    files->refuse = false;
}

struct Scale : geom::IScaleable
{
    Vec3 value = {1, 2, 4};
    Vec3 secondValue = {2, 3, 5};
    mutable unsigned reads = 0;
    bool changeOnSecondRead = false;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned) const override { std::abort(); }
    const Vec3& getScale() const override
    { effects.push_back("get-scale"); return ++reads == 2 && changeOnSecondRead ? secondValue : value; }
    void setScale(const Vec3& next) override { effects.push_back("set-scale"); value = next; }
};
struct DisplayEntry : EntryPoint
{
    Scale scale;
    std::string label;
    bool isEntry = true, scalable = true;
    std::vector<std::pair<unsigned, unsigned>> flags;
    DisplayEntry(EntryPointTemplate* value, const char* name) : EntryPoint(value), label(name) { m_flags = 0x80; }
    void cacheGeometry(bool cached) { m_geometry = cached ? &scale : nullptr; }
    void* queryInterface(unsigned iid) const override
    {
        if (iid == IID_IEntryPointObject)
        {
            effects.push_back(label + ":entry");
            return isEntry ? EntryPoint::queryInterface(iid) : nullptr;
        }
        verify(iid == IID_IObject, "entry display queries IObject");
        effects.push_back(label + ":object");
        return EntryPoint::queryInterface(iid);
    }
    IBase* queryComponent(unsigned component, unsigned iid) override
    {
        verify(component == geom::IID_IGeometry && iid == geom::IID_IScaleable, "entry display scale interface");
        effects.push_back(label + ":scale");
        return scalable ? &scale : nullptr;
    }
    void updateFlags(unsigned set, unsigned clear) override
    {
        effects.push_back(label + ":flags"); flags.emplace_back(set, clear);
        m_flags = (m_flags & ~clear) | set;
    }
};

// ELF 0x08818470 discards the setter's Boolean result. 0x08331E30 walks registered
// entries in key order, scales when available, then sets flag 2 for either input.
// 0x0831B8F0 adds an IObject query only for an empty geometry cache.
static void entryDisplay(Objects* objects)
{
#if !DEDICATED
    // Model unavailable renderer services: no geometry instance or graphics device is created.
    auto* savedGeometry = g_geometryTemplateManager; g_geometryTemplateManager = nullptr;
#endif
    auto* value = new EntryPointTemplate; value->m_entryRadius = 2.3f;
    auto* scaled = new DisplayEntry(value, "scaled"); scaled->cacheGeometry(true);
    auto* bare = new DisplayEntry(value, "bare"); bare->scalable = false; bare->cacheGeometry(false);
    auto* nonEntry = new DisplayEntry(value, "other"); nonEntry->isEntry = false;
    auto* gridOnly = new DisplayEntry(value, "grid-only");
    objects->registered = {{30, bare}, {10, nonEntry}, {20, scaled}};
    objects->grid[1] = gridOnly;
    for (const char* input : {"1", "0"})
    {
        effects.clear(); scaled->scale.value = {1, 2, 4};
        verify(call("editor", "ShowEntryPoints", {input}).empty()
               && !row("editor", "ShowEntryPoints")->hasReturnValue(), "entry display setter discards input result");
        verify(effects == std::vector<std::string>({"other:entry", "scaled:entry", "scaled:object", "scaled:object",
                   "scaled:scale", "get-scale", "get-scale", "set-scale", "scaled:object", "scaled:object", "scaled:flags",
                   "bare:entry", "bare:object", "bare:object", "bare:scale", "bare:object", "bare:object", "bare:object", "bare:flags"}),
               "entry display filters registry and preserves scale, geometry and flag call order");
        verify(scaled->scale.value.x == 5 && scaled->scale.value.y == 6 && scaled->scale.value.z == 8,
               "entry display expands axes by twice radius minus 0.6");
        verify(scaled->flags.back() == std::make_pair(2u, 0u) && bare->flags.back() == std::make_pair(2u, 0u)
               && scaled->getFlags() == 0x82 && bare->getFlags() == 0x82
               && nonEntry->flags.empty() && gridOnly->flags.empty(), "both inputs set flag 2 only on registered entry objects");
        effects.clear();
        verify(call("editor", "ShowEntryPoints") == "0" && effects.empty(), "entry display query byte is unchanged and does not walk objects");
    }
    verify(scaled->flags.size() == 2 && bare->flags.size() == 2, "one flag update per registered entry per setter");
    objects->registered = {{1, scaled}};
    scaled->scale.value = {1, 2, 4}; scaled->scale.reads = 0; scaled->scale.changeOnSecondRead = true;
    call("editor", "ShowEntryPoints", {"1"});
    verify(scaled->scale.reads == 2 && scaled->scale.value.x == 10
           && scaled->scale.value.y == 9 && scaled->scale.value.z == 10,
           "entry display multiplies factors by the freshly queried scale");
    scaled->scale.changeOnSecondRead = false;
    // A small radius clamps negative factors; all three axes still use the second scale query.
    value->m_entryRadius = 0; scaled->scale.value = {0.1f, 0.2f, 0.4f};
    call("editor", "ShowEntryPoints", {"0"});
    verify(std::fabs(scaled->scale.value.x - 0.005f) < 0.000001f
           && std::fabs(scaled->scale.value.y - 0.01f) < 0.000001f
           && std::fabs(scaled->scale.value.z - 0.02f) < 0.000001f, "entry display clamps scale factors to 0.05");
    objects->registered.clear(); objects->grid.clear();
    effects.clear();
    verify(call("editor", "ShowEntryPoints", {"1"}).empty() && effects.empty(), "empty entry registry has no effects");
#if !DEDICATED
    g_geometryTemplateManager = savedGeometry;
#endif
}

static void settingsCommands()
{
    auto* savedManager = io::settingsManager;
    auto* savedEvents = eventManager;
    io::settingsManager = new io::SettingsManagerBase;
    eventManager = nullptr;
    for (const char* name : {"console_integer", "console_float", "console_unsigned",
                             "console_string", "console_boolean"})
        io::settingsManager->m_registeredVars.insert(name);
    verify(call("SettingsManager", "intSet", {"unregistered", "42"}) == "0"
           && !settings->intExists("unregistered"), "unregistered integer write is refused");
    verify(call("SettingsManager", "intSet", {"console_integer", "-7"}) == "1"
           && call("SettingsManager", "intGet", {"console_integer"}) == "-7",
           "registered integer commands are available in each game image");
    verify(call("SettingsManager", "floatSet", {"console_float", "1.25"}) == "1"
           && settings->floatGet("console_float", 0.0f) == 1.25f,
           "registered floating write forwards the converted value");
    verify(call("SettingsManager", "U32Set", {"console_unsigned", "4294967295"}) == "1"
           && call("SettingsManager", "U32Get", {"console_unsigned"}) == "4294967295",
           "registered unsigned commands preserve all 32 bits");
    settings->stringSet("console_string", "stored text");
    settings->boolSet("console_boolean", true);
    verify(call("SettingsManager", "stringGet", {"console_string"}) == "stored text"
           && call("SettingsManager", "boolGet", {"console_boolean"}) == "1",
           "registered string and Boolean getters return stored values");
    for (const auto& entry : {std::make_pair("stringGet", "UnSet"), std::make_pair("boolGet", "0"),
                              std::make_pair("intGet", "-1"), std::make_pair("U32Get", "0")})
        verify(call("SettingsManager", entry.first, {"unregistered"}) == entry.second,
               "unregistered getters publish their typed fallback");
    io::settingsManager = savedManager;
    eventManager = savedEvents;
}
struct SoundEngineCommands : NullSoundEngine
{
    float value = 0, fade = 0;
    bool interactive = false;
    unsigned calls = 0;
    void setMasterVolume(float input) override { value = input; }
    float getMasterVolume() const override { return value; }
    void setListenerReverb(float input) override { value = input; }
    float getListenerReverb() const override { return value; }
    void setDopplerEffect(float input) override { value = input; }
    float getDopplerEffect() const override { return value; }
    void setInteractiveMode(bool input) override { interactive = input; }
    bool getInteractiveMode() const override { return interactive; }
    void removeAllTriggers() override { ++calls; }
    bool playMusic() override { ++calls; return true; }
    bool stopMusic(float input) override { ++calls; fade = input; return true; }
};
struct SoundFacadeCommands : BfSoundNull
{
    SoundEngineCommands* output = new SoundEngineCommands;
    mutable std::function<void()> onQuery;
    std::function<void()> onCall;
    std::vector<std::string> names;
    std::vector<float> values;
    unsigned calls = 0;
    bool stats = false, sources = false;
    ISoundEngine* engine() const override { if (onQuery) onQuery(); return output; }
    void capture(const std::string& name)
    { if (onCall) onCall(); names = {name}; ++calls; }
    int initialize(int quality, const std::string& provider, int voices) override
    { capture(provider); values = {float(quality), float(voices)}; return 7; }
    void addSound(const std::string& name) override { capture(name); }
    void playSound(const std::string& name) override { capture(name); }
    void stopSound(const std::string& name) override { capture(name); }
    void addTrigger(const std::string& name) override { capture(name); }
    void setReverb(const std::string& name) override { capture(name); }
    void windSetup(const std::string& name, float value) override { capture(name); values = {value}; }
    void setProperty(const std::string& name, float value) override { capture(name); values = {value}; }
    std::string getProperty(const std::string& name) const override
    { const_cast<SoundFacadeCommands*>(this)->capture(name); return "discarded"; }
    void addMenuSound(const std::string& name, const std::string& file, float volume, bool loop) override
    { if (onCall) onCall(); names = {name, file}; values = {volume, float(loop)}; ++calls; }
    void tinnitusSetup(const std::string& name, float attack, float hold, float release, float volume) override
    { capture(name); values = {attack, hold, release, volume}; }
    void tweakTemplate(const std::string& name, float a, float b, float c, float d, float e, float f) override
    { capture(name); values = {a, b, c, d, e, f}; }
    bool loadMusic(const std::string& name) override { capture(name); return true; }
    void setShowStats(bool value) override { stats = value; }
    bool getShowStats() const override { return stats; }
    void setShowSoundSources(bool value) override { sources = value; }
    bool getShowSoundSources() const override { return sources; }
    std::string getAllSoundTemplates() const override { return "templates"; }
    void setVolumeForGroup(int group, float volume) override { values = {float(group), volume}; ++calls; }
    float getVolumeForGroup(int group) const override
    { auto* self = const_cast<SoundFacadeCommands*>(this); self->values = {float(group)}; ++self->calls; return 0.5f; }
};
static void soundCommands()
{
    auto* saved = g_bfSound;
    auto* sound = new SoundFacadeCommands;
    g_bfSound = sound;
    for (const char* name : {"masterVolume", "listenerReverb", "dopplerEffect"})
    {
        auto* binding = row("sound", name);
        sound->onQuery = [binding] { static_cast<ConsoleObjectBaseImpl*>(binding)->setArgFromString(1, "9"); };
        std::string input = "0.25";
        verify(binding->execute(&input, 1).empty() && !binding->hasReturnValue(), "sound engine SET has no result");
        sound->onQuery = {};
        verify(binding->execute(nullptr, 0) == "0.25", "sound engine property captures input before querying engine");
    }
    for (const char* name : {"interactiveMode", "showStats", "showSoundSources"})
    { call("sound", name, {"1"}); verify(call("sound", name) == "1", "sound Boolean property dispatch"); }
    const struct { const char* name; std::vector<std::string> args; unsigned stringIndex; std::vector<float> values; } commands[] = {
        {"initialize", {"2", "sound-name", "16"}, 1, {2, 16}},
        {"addSound", {"sound-name"}, 0, {}}, {"playSound", {"sound-name"}, 0, {}},
        {"stopSound", {"sound-name"}, 0, {}}, {"addTrigger", {"sound-name"}, 0, {}},
        {"setReverb", {"sound-name"}, 0, {}}, {"windSetup", {"sound-name", "2"}, 0, {2}},
        {"setProperty", {"sound-name", "3"}, 0, {3}}, {"getProperty", {"sound-name"}, 0, {}},
        {"tinnitusSetup", {"sound-name", "1", "2", "3", "4"}, 0, {1, 2, 3, 4}},
        {"tweakTemplate", {"sound-name", "1", "2", "3", "4", "5", "6"}, 0, {1, 2, 3, 4, 5, 6}},
        {"loadMusic", {"sound-name"}, 0, {}}
    };
    for (const auto& entry : commands)
    {
        auto args = entry.args;
        auto* binding = row("sound", entry.name);
        const unsigned calls = sound->calls;
        sound->values.clear();
        sound->onCall = [&args, &entry] { args[entry.stringIndex] = "changed-during-call"; };
        verify(binding->execute(args.data(), int(args.size())).empty() && !binding->hasReturnValue(),
               "sound method discards the receiver result");
        sound->onCall = {};
        verify(sound->calls == calls + 1 && sound->names == std::vector<std::string>{"sound-name"}
               && sound->values == entry.values, "sound method owns its input and forwards typed arguments");
    }
    for (unsigned count : {2u, 3u, 4u})
    {
        std::string args[] = {"menu-name", "menu-file", "0.25", "1"};
        sound->onCall = [&args] { args[0] = args[1] = "changed-during-call"; };
        auto* binding = row("sound", "addMenuSound");
        verify(binding->execute(args, count).empty() && !binding->hasReturnValue(), "menu sound SET has no result");
        sound->onCall = {};
        verify(sound->names == std::vector<std::string>({"menu-name", "menu-file"})
               && sound->values == std::vector<float>({count >= 3 ? 0.25f : 1.0f, count == 4 ? 1.0f : 0.0f}),
               "menu sound snapshots both names and supplies omitted defaults");
    }
    auto* stop = row("sound", "stopMusic");
    sound->onQuery = [stop] { static_cast<ConsoleObjectBaseImpl*>(stop)->setArgFromString(1, "9"); };
    std::string fade = "2";
    verify(stop->execute(&fade, 1).empty() && !stop->hasReturnValue() && sound->output->fade == 2,
           "stop music captures fade before querying engine and discards result");
    sound->onQuery = {};
    for (const char* name : {"removeAllTriggers", "playMusic"})
    { auto* binding = row("sound", name); verify(binding->execute(nullptr, 0).empty() && !binding->hasReturnValue(), "sound engine command discards result"); }
    verify(sound->output->calls == 3, "sound engine commands dispatch once each");
    verify(call("sound", "getAllSoundTemplates") == "templates", "sound template listing publishes the returned string");
    call("sound", "setVolumeForGroup", {"3", "0.75"});
    verify(sound->values == std::vector<float>({3, 0.75f}), "sound group setter forwards both arguments");
    auto* group = row("sound", "getVolumeForGroup");
    std::string index = "2";
    verify(group->execute(&index, 1).empty() && !group->hasReturnValue() && sound->values == std::vector<float>{2},
           "sound group getter discards its advertised float result");
    g_bfSound = saved;
}
struct ControlMapCommands : io::ControlMap
{
    std::vector<int> values;
    float threshold = 0;
    unsigned calls = 0;
    bool dumped = false;
    bool record(std::initializer_list<int> args) { values = args; ++calls; return false; }
    bool addAxisMapping(int id, io::InputDeviceFlags device, io::InputDeviceAxes axis, bool invert, bool alternate) override
    { return record({id, device, axis, invert, alternate}); }
    bool addAxisMapping(int id, io::InputDeviceFlags device, io::InputDeviceButtons positive, io::InputDeviceButtons negative, bool alternate) override
    { return record({id, device, positive, negative, alternate}); }
    bool addAxisMapping(int id, io::InputDeviceFlags device, io::InputDeviceKeys positive, io::InputDeviceKeys negative, bool alternate) override
    { return record({id, device, positive, negative, alternate}); }
    bool addAxisMapping(int id, io::InputDeviceFlags device, io::InputDeviceKeys key, io::InputDeviceFlags second, io::InputDeviceButtons button, bool alternate) override
    { return record({id, device, key, second, button, alternate}); }
    bool addAxisMapping(int id, io::InputDeviceFlags device, io::InputDeviceButtons button, io::InputDeviceFlags second, io::InputDeviceKeys key, bool alternate) override
    { return record({id, device, button, second, key, alternate}); }
    bool addTriggerMapping(int id, io::InputDeviceFlags device, io::InputDeviceButtons button, float value, bool alternate) override
    { threshold = value; return record({id, device, button, alternate}); }
    bool addTriggerMapping(int id, io::InputDeviceFlags device, io::InputDeviceKeys key, float value, bool alternate) override
    { threshold = value; return record({id, device, key, alternate}); }
    bool addTriggerMapping(int id, int second, io::InputDeviceFlags device, io::InputDeviceAxes axis, bool alternate, float a, float b) override
    { verify(a == 0 && b == 0, "axis-trigger supplies both zero floating arguments"); return record({id, second, device, axis, alternate}); }
    void dump(bool detailed) override { dumped = detailed; }
};
struct ControlManagerCommands : io::ControlMapManager
{
    ControlMapCommands* map = new ControlMapCommands;
    std::function<void()> onName;
    std::string name;
    io::IControlMap* getActive() const override { return map; }
    void setActive(const std::string& input) override { if (onName) onName(); name = input; }
    void deleteControlMap(const std::string& input) override { if (onName) onName(); name = input; }
};
static void controlCommands()
{
    auto* saved = io::controlMapManager;
    auto* manager = new ControlManagerCommands;
    io::controlMapManager = manager;
    for (const char* name : {"setActive", "deleteControlMap"})
    {
        auto* binding = row("controlMap", name);
        std::string input = "snapshot-map";
        manager->onName = [&input] { input = "changed-during-call"; };
        verify(binding->execute(&input, 1).empty() && !binding->hasReturnValue(), "control-map name command has no result");
        manager->onName = {};
        verify(manager->name == "snapshot-map", "control-map name command owns its input");
    }
    const struct { const char* name; std::vector<std::string> args; std::vector<int> values; } mappings[] = {
        {"addAxisToAxisMapping", {"3", "IDFMouse", "IDAxis_1", "1"}, {3, io::IDFMouse, io::IDAxis_1, 1, 0}},
        {"addButtonsToAxisMapping", {"3", "IDFMouse", "IDButton_0", "IDButton_1"}, {3, io::IDFMouse, io::IDButton_0, io::IDButton_1, 0}},
        {"addKeysToAxisMapping", {"3", "IDFKeyboard", "IDKey_W", "IDKey_S"}, {3, io::IDFKeyboard, io::IDKey_W, io::IDKey_S, 0}},
        {"addKeyAndButtonToAxisMapping", {"3", "IDFKeyboard", "IDKey_W", "IDFMouse", "IDButton_0"}, {3, io::IDFKeyboard, io::IDKey_W, io::IDFMouse, io::IDButton_0, 0}},
        {"addButtonAndKeyToAxisMapping", {"3", "IDFMouse", "IDButton_0", "IDFKeyboard", "IDKey_W"}, {3, io::IDFMouse, io::IDButton_0, io::IDFKeyboard, io::IDKey_W, 0}},
        {"addButtonToTriggerMapping", {"3", "IDFMouse", "IDButton_0", "0.25"}, {3, io::IDFMouse, io::IDButton_0, 0}},
        {"AddKeyToTriggerMapping", {"3", "IDFKeyboard", "IDKey_W", "0.25"}, {3, io::IDFKeyboard, io::IDKey_W, 0}},
        {"addAxisToTriggerMapping", {"3", "4", "IDFMouse", "IDAxis_1"}, {3, 4, io::IDFMouse, io::IDAxis_1, 0}}
    };
    for (const auto& entry : mappings)
        for (bool alternate : {false, true})
        {
            auto args = entry.args;
            auto expected = entry.values;
            if (alternate) { args.push_back("1"); expected.back() = 1; }
            auto* binding = row("controlMap", entry.name);
            const unsigned calls = manager->map->calls;
            verify(binding->execute(args.data(), int(args.size())).empty() && !binding->hasReturnValue(),
                   "control-map mapping discards the Boolean receiver result");
            verify(manager->map->calls == calls + 1 && manager->map->values == expected,
                   "control-map mapping preserves types, order and omitted alternate default");
        }
    verify(manager->map->threshold == 0.25f, "trigger mapping preserves its floating threshold");
    call("controlMap", "dump"); verify(manager->map->dumped, "map dump supplies true");
    for (const char* name : {"setButtonRiseTime", "setButtonFallTime", "setDoubleTapTime", "setYawFactor", "setPitchFactor"})
    { auto* binding = row("controlMap", name); std::string value = "0.25"; verify(binding->execute(&value, 1).empty() && !binding->hasReturnValue(), "control-map scalar setter dispatch"); }
    for (const char* name : {"mouseSensitivity", "keyboardSensitivity"})
    { call("controlMap", name, {"0.25"}); verify(call("controlMap", name) == "0.25", "control-map sensitivity round trip"); }
    call("controlMap", "InvertMouse", {"1"}); verify(call("controlMap", "InvertMouse") == "1", "control-map inversion round trip");
    io::controlMapManager = saved;
}
struct UnavailableDemoClient : ConsoleGameProbe
{
    mutable unsigned queries = 0;
    void* queryInterface(unsigned iid) const override
    { verify(iid == IID_IGameClient, "demo activity queries the game client interface"); ++queries; return nullptr; }
};
static void demoAvailability()
{
    auto* savedEngine = bf2Engine;
    auto* savedGame = game;
    bf2Engine = nullptr;
    // ELF defaults 0x08571937 / executor 0x085742F0; dedicated PE 0x759920 / 0x4112D0.
    auto* lock = row("game", "lockFps");
    verify(!lock->isActive() && lock->getAccess() == 1 && lock->getCategory() == 0 &&
           lock->isSetGet() && lock->isDynamic() && lock->getMinNoArgs() == 0 &&
           lock->getMaxNoArgs() == 1 && std::string(lock->getArgType(0)) == "int" &&
           std::string(lock->getReturnType()) == "int", "frame limiter metadata and engine gate");
    unsigned lockCount = 0;
    for (auto* entry : mainConsoleObjects->getConsoleObjects())
        if (std::string(entry->getFunctionName()) == "lockFps")
        {
            ++lockCount;
            verify(std::string(entry->getObjectName()) == "game", "frame limiter belongs to Game");
        }
    verify(lockCount == 1, "frame limiter has one registration in each image");
    auto* allow = row("game", "allowToggleFullscreen");
    verify(!allow->isActive() && allow->getMinNoArgs() == 0 && allow->getMaxNoArgs() == 1
           && std::string(allow->getReturnType()) == "bool", "fullscreen permission is registered and requires the engine");
    verify(!row("demo", "shutdownDemo")->isActive(), "demo shutdown is registered and requires the engine");
    auto* receiver = new UnavailableDemoClient;
    game = receiver;
    for (const char* name : {"restartDemo", "togglePlayerDemo", "toggleCameraDemo", "toggleDemoPauseOrPlay"})
    {
        auto* binding = row("demo", name);
        const unsigned queries = receiver->queries;
        verify(!binding->isActive() && receiver->queries == queries + 1,
               "demo command is registered but unavailable without the game client");
        verify(!binding->isDynamic() && std::string(binding->getReturnType()) == "void"
               && binding->getMinNoArgs() == (std::string(name) == "togglePlayerDemo" ? 1 : 0),
               "demo command preserves static metadata and argument count");
    }
    game = savedGame;
    bf2Engine = savedEngine;
}
static void run(void (*check)(bool, const char*))
{
    verify = check;
    auto* savedClasses = classManager; auto* savedEvents = eventManager; auto* savedSettings = settings;
    auto* savedObjects = objectManager; auto* savedTemplates = objectTemplateManager; auto* savedGame = game;
    auto* savedObjectOwner = Object::mObjectManager;
    auto* savedFiles = io::fileManager; auto* savedConsole = io::mainConsole;
    auto* classes = new Classes; classManager = classes; eventManager = new EventManager; settings = new SettingsRepostitory;
    auto* objects = new Objects; objectManager = objects; Object::mObjectManager = objects;
    auto* templates = new Templates; objectTemplateManager = templates;
    auto* files = new Files; io::fileManager = files;
    auto* console = new io::OldConsole; io::mainConsole = console; console->setAccess(2);
    auto* receiver = new Game; game = receiver;
    std::vector<ConsoleObject*> added;
    for (const char* tag : {"tool.moduleToolObject", "hfe.game", "game.localprofile", "menu.swiffHost", "io.FileManager", "sound.bfsound", "io.ControlMap"})
        for (auto* entry : consoleBindingList(tag))
        {
            const auto& registered = mainConsoleObjects->getConsoleObjects();
            if (std::find(registered.begin(), registered.end(), entry) == registered.end())
            { ConsoleObjectList list{entry}; mainConsoleObjects->registerConsoleObjects(list); added.push_back(entry); }
        }
    metadata();
    settingsCommands();
    soundCommands();
    controlCommands();
    demoAvailability();
    auto* unload = row("game", "unload");
    verify(unload->isDynamic() && !unload->isSetGet() && !unload->hasRange() && unload->getAccess() == 2
           && unload->getCategory() == 0 && unload->getMinNoArgs() == 0 && unload->getMaxNoArgs() == 0
           && std::string(unload->getReturnType()) == "bool", "unload metadata");
    game = nullptr; verify(!unload->isActive(), "unload needs game"); game = receiver;
    receiver->available = false; verify(!unload->isActive(), "unload needs IGame"); receiver->available = true;
    verify(call("game", "unload") == "0", "unload false result"); receiver->answer = true;
    verify(call("game", "unload") == "1" && receiver->unloads == 2, "unload true result and typed dispatch");
    verify(call("object", "list").empty() && call("editor", "listObjects").empty(), "empty object lists");
    verify(call("object", "deleteAll").empty() && !row("object", "deleteAll")->hasReturnValue(), "deleteAll discards result");
    verify(call("editor", "deleteAllObjects").empty() && !row("editor", "deleteAllObjects")->hasReturnValue(), "editor deletion discards result");
    for (const char* object : {"object", "editor"})
    {
        const char* save = std::string(object) == "object" ? "saveAll" : "saveAllObjects";
        const char* load = std::string(object) == "object" ? "loadAll" : "loadAllObjects";
        verify(call(object, save) == "1" && files->writes.back() == "level/Objects.con", "default object save path");
        verify(call(object, save, {"custom.con"}) == "1" && files->writes.back() == "custom.con", "explicit object save path");
        verify(call(object, load) == "1" && files->reads.back() == "level/Objects.con", "default object load path");
        verify(call(object, load, {"custom.con"}) == "1" && files->reads.back() == "level/custom.con", "explicit object load path");
    }
    for (const char* object : {"objectTemplate", "editor"})
    {
        const char* name = std::string(object) == "objectTemplate" ? "saveAll" : "saveAllTemplates";
        verify(call(object, name) == "1" && files->writes.back() == "object/ObjectTemplates.con", "default template save path");
    }
    verify(call("editor", "saveAllTemplatesAndObjects") == "1" && files->writes.back() == "level/Objects.con", "combined save");
    files->writes.clear(); verify(call("editor", "saveAllSpawners") == "1" && files->writes.size() == 6, "spawner files and templates");
    files->writes.clear(); call("editor", "saveSpawners", {"1", "0", "1"});
    verify(files->writes == std::vector<std::string>({"temp/SoldierSpawns.con", "temp/SoldierSpawnTemplates.con",
            "temp/ControlPoints.con", "temp/ControlPointTemplates.con"}), "spawner flags and file order");
    call("objectTemplate", "updateAll"); call("editor", "updateAllTemplates");
    call("objectTemplate", "update"); call("editor", "updateTemplate");
    reloads(classes, templates, objects, files, receiver);
    stops([] { call("editor", "saveAllUsedTemplates", {"used.con"}); }, "[FRONTIER] dice::hfe::tool::ObjectTemplateAdm::saveAllUsedTemplates");
    files->refuse = true;
    verify(call("editor", "saveAllUsedTemplates", {"refused.con"}) == "0", "used templates preserves open refusal");
    files->refuse = false;
    verify(call("editor", "saveFolderToArchive", {"folder", "1", "0"}) == "0", "archive zero-file refusal");
    verify(call("editor", "saveAllEffects").empty(), "empty shipped effects command");
    for (const char* value : {"1", "0"})
    { verify(call("editor", "saveVehicles", {value}).empty(), "saveVehicles setter has no result");
      verify(call("editor", "saveVehicles") == value, "saveVehicles byte round trip"); }
    verify(call("editor", "ShowEntryPoints") == "0", "entry point flag initial byte");
    entryDisplay(objects);
    verify(call("editor", "listMeshes") == "mesh/tree.\n" && call("editor", "listTextures") == "texture/tree.dds\n", "asset text results");
    call("editor", "createNewLayer", {"one"});
    std::string second = "two"; row("editor", "createNewLayer", 1)->execute(&second, 1);
    verify(call("editor", "getActiveLayer") == "two" && call("editor", "getActiveLayerId") == "2", "both layer registrations dispatch");
    call("editor", "hideLayer"); verify(tool::objectTemplateAdm.isLayerHidden(2), "hide defaults to active layer");
    call("editor", "showLayer"); verify(!tool::objectTemplateAdm.isLayerHidden(2), "show defaults to active layer");
    call("editor", "renameLayer", {"renamed"});
    verify(tool::objectTemplateAdm.getLayerId("renamed") == 2 && call("editor", "getActiveLayer") == "two", "rename keeps stale active name");
    call("editor", "renameLayer", {"again", "renamed"});
    call("editor", "setActiveLayer", {"again"}); call("editor", "removeLayer");
    verify(tool::objectTemplateAdm.getLayerId("again") == -1, "remove defaults to active name");
    call("editor", "setActiveLayer"); verify(call("editor", "getActiveLayer") == "main", "omitted layer name selects main");
    call("editor", "setActiveLayerId", {"1"}); verify(call("editor", "getActiveLayer") == "one", "integer layer selection");
    call("editor", "setActiveLayerId"); verify(call("editor", "getActiveLayerId") == "0", "omitted layer ID selects zero");
    verify(call("editor", "listLayers").find("1 one ") != std::string::npos, "layer listing");
    call("editor", "hideLayer", {"one"}); call("editor", "showLayer", {"one"}); call("editor", "removeLayer", {"one"});
    call("editor", "deleteAllLayers"); verify(call("editor", "listLayers").empty(), "clear layers");
    tool::objectTemplateAdm.createNewLayer("main"); tool::ObjectTemplateAdm::mActiveLayer = "None"; tool::ObjectTemplateAdm::mActiveLayerId = -1;
    auto* objectTemplate = new Template; objectTemplate->setName("fixture");
    templates->named["fixture"] = objectTemplate; templates->registerTemplateClass(0x12345, "Fixture");
    templates->getGlobalTemplateList()->push_back(objectTemplate); templates->setActiveObjectTemplate(objectTemplate);
    verify(call("editor", "listTemplates") == "fixture\n" && call("editor", "listTemplates", {"FIX"}) == "fixture\n", "template prefix result");
    verify(call("objectTemplate", "list") == "fixture\n"
           && call("objectTemplate", "list", {"FIX"}) == "fixture\n"
           && call("objectTemplate", "list", {"missing"}).empty(), "template list uses the administrator's case-insensitive prefix");
    verify(call("editor", "listAllVehicles").empty(), "vehicle selector excludes base template");
    objectTemplate->vehicle = true; verify(call("editor", "listAllVehicles") == "fixture\n", "vehicle template list"); objectTemplate->vehicle = false;
    verify(call("objectTemplate", "info") == call("objectTemplate", "info", {"fixture"}), "template info active and explicit");
    verify(call("objectTemplate", "save") == "0" && call("objectTemplate", "save", {"fixture"}) == "0", "template save retains flag refusal");
    verify(call("editor", "setActiveObjectTemplate", {"fixture"}).empty() && !row("editor", "setActiveObjectTemplate")->hasReturnValue(), "template setter discards pointer");
    call("editor", "setActiveObjectTemplate"); call("objectTemplate", "update", {"fixture"}); call("editor", "updateTemplate", {"fixture"});
    verify(call("editor", "printTemplateCreationScript") == "template-script\n"
           && call("editor", "printTemplateCreationScript", {"fixture"}) == "template-script\n", "template script active and explicit");
    verify(call("editor", "saveTemplateToFile", {"fixture", "ignored"}).empty()
           && !row("editor", "saveTemplateToFile")->hasReturnValue(), "saveTemplateToFile discards Boolean");
    verify(call("editor", "saveTemplateTreeStructure", {"fixture", "tree.txt"}) == "1"
           && files->writes.back() == "tree.txt", "integer tree success");
    verify(call("editor", "saveTemplateTreeStructure", {"absent", "tree.txt"}) == "0", "integer tree missing template");
    const bool errorWasOn = debugOn[DebugTypeError]; debugOn[DebugTypeError] = false;
    call("editor", "quickReloadTemplate", {"fixture"}); call("editor", "quickReloadActiveTemplate");
    debugOn[DebugTypeError] = errorWasOn;
    auto* live = new Live(objectTemplate); live->setName("live"); live->setAbsolutePosition(Vec3{3, -4, 5});
    objects->grid[1] = live; objects->setActiveObject(live);
    verify(call("object", "setObjectToGround", {"live"}) == "3/-4/5" && call("object", "setObjectToGround", {"absent"}) == "0/0/0", "proxy ground result");
    verify(call("object", "getGroundPos", {"1.25/-2/3.5"}) == "1.25/-2/3.5", "Vec3 argument and result");
    std::ostringstream objectList; objectList << static_cast<const void*>(static_cast<IObject*>(live)) << '\n';
    verify(call("object", "list") == objectList.str() && call("editor", "listObjects") == objectList.str(), "object lists publish pointer rows");
    for (const char* name : {"listObjectsOfTemplate", "printObjectCreationScript"})
        verify(call("editor", name) == call("editor", name, {std::string(name) == "listObjectsOfTemplate" ? "fixture" : "live"}), "active and explicit object text");
    call("editor", "start"); call("editor", "stop", {"live"}); call("editor", "start", {"live"}); call("editor", "stop");
    verify(live->messages == std::vector<int>({0, 1, 0, 1}), "preview message dispatch");
    call("editor", "setActiveObject", {"live"}); call("editor", "setActiveObject");
    verify(objects->getActiveObject() == live && !row("editor", "setActiveObject")->hasReturnValue(), "active object setter discards result");
    call("editor", "deleteObject", {"live"}); objects->setActiveObject(live); call("editor", "deleteObject");
    verify(receiver->deleted.size() == 2 && receiver->deleted.front() == live, "object deletion explicit and active");
    templates->setActiveObjectTemplate(objectTemplate); call("editor", "deleteTemplate", {"fixture"});
    templates->setActiveObjectTemplate(objectTemplate); call("editor", "deleteTemplate");
    verify(templates->deleted.size() == 2 && templates->deleted.front() == objectTemplate, "template deletion explicit and active");
    templates->setActiveObjectTemplate(objectTemplate);
    const unsigned scripts = live->scripts;
    call("objectTemplate", "update"); call("objectTemplate", "update", {"fixture"});
    call("editor", "updateTemplate"); call("editor", "updateTemplate", {"fixture"});
    verify(live->scripts == scripts + 4, "template update bindings serialize matching objects");
    live->setPreviewParent(live);
    call("objectTemplate", "updateAll"); call("editor", "updateAllTemplates");
    verify(live->scripts == scripts + 6, "update-all bindings select parented objects"); live->setPreviewParent(nullptr);
    receiver->deleted.clear(); objects->setActiveObject(live);
    call("object", "deleteAll"); call("editor", "deleteAllObjects");
    verify(receiver->deleted == std::vector<IObject*>({live, live}) && !objects->getActiveObject(), "delete-all bindings destroy grid objects and clear selection");
    objects->grid.clear();
#if !DEDICATED
    auto* oldProfile = g_localProfileManager; auto* oldHost = g_swiffHost;
    g_localProfileManager = nullptr; auto* save = row("localProfile", "save"); verify(!save->isActive(), "profile save needs manager");
    auto* profiles = new LocalProfileManager; g_localProfileManager = profiles;
    // BF2.exe 412043/4121AC/412318/412484/412732: live get/set properties.
    for (const char* name : {"setName", "setNick", "setGamespyNick", "setEmail", "setNumTimesLoggedIn"}) {
        auto* property = row("localProfile", name);
        verify(property->getType() == 1 && property->isSetGet() && property->isDynamic()
               && property->getMinNoArgs() == 0 && property->getMaxNoArgs() == 1,
               "profile property shape permits zero arguments");
        const bool numeric = std::string(name) == "setNumTimesLoggedIn";
        verify(std::string(property->getReturnType()) == (numeric ? "int" : "std::string"),
               "profile property result type");
        verify(call("localProfile", name) == (numeric ? "0" : "") && property->hasReturnValue(),
               "profile zero-argument read without a selected profile");
        call("localProfile", name, {numeric ? "17" : "test value"});
        verify(!property->hasReturnValue(), "profile setter has no reply");
    }
    auto* password = row("localProfile", "setPassword");
    verify(password->getType() == 3 && password->isDynamic() && !password->isSetGet()
           && password->getMinNoArgs() == 1 && password->getMaxNoArgs() == 1
           && std::string(password->getReturnType()) == "std::string", "password write-only metadata");
    call("localProfile", "setPassword", {""});
    verify(!password->hasReturnValue(), "password executor discards its reply");
    verify(save->isDynamic() && save->getAccess() == 1 && save->getMinNoArgs() == 0 && save->getMaxNoArgs() == 0
           && std::string(save->getReturnType()) == "bool" && call("localProfile", "save") == "0", "profile save typed refusal without profile");
    struct Host : SwiffHostStandIn {
        int skips = 10, scrollWrites = 0; bool scroller = false; std::string image;
        int getIntE94() override { return skips; } void setIntE94(int value) override { skips = value; }
        bool preloadTexture(const std::string& value) override { image = value; return false; }
        void setFlagF10(bool value) override { scroller = value; ++scrollWrites; }
    };
    auto* host = new Host; g_swiffHost = nullptr;
    for (const char* name : {"serverBrowserFrameSkips", "loadImage", "enableScroller"}) verify(!row("swiffHost", name)->isActive(), "host binding needs singleton");
    g_swiffHost = host;
    auto* skips = row("swiffHost", "serverBrowserFrameSkips");
    verify(skips->isDynamic() && skips->isSetGet() && !skips->hasRange() && skips->getMinNoArgs() == 0
           && skips->getMaxNoArgs() == 1 && std::string(skips->getReturnType()) == "int", "browser frame skip property metadata");
    for (const char* value : {"-3", "0", "22"})
    { call("swiffHost", "serverBrowserFrameSkips", {value}); verify(call("swiffHost", "serverBrowserFrameSkips") == value, "browser frame skips unclamped round trip"); }
    for (const char* name : {"loadImage", "enableScroller"})
    { auto* entry = row("swiffHost", name); verify(!entry->isDynamic() && !entry->isSetGet() && !entry->hasRange()
           && entry->getMinNoArgs() == 1 && entry->getMaxNoArgs() == 1 && std::string(entry->getReturnType()) == "void", "host command metadata"); }
    verify(call("swiffHost", "loadImage", {"path with spaces.dds"}).empty() && host->image == "path with spaces.dds", "image preload keeps copied string and discards refusal");
    call("swiffHost", "enableScroller", {"1"}); verify(host->scroller, "scroller true");
    call("swiffHost", "enableScroller", {"0"}); verify(!host->scroller && host->scrollWrites == 2, "scroller false");
    g_localProfileManager = oldProfile; g_swiffHost = oldHost;
#endif
    ConsoleObjectList remove(added.begin(), added.end()); mainConsoleObjects->unregisterConsoleObjects(remove);
    classManager = savedClasses; eventManager = savedEvents; settings = savedSettings;
    objectManager = savedObjects; objectTemplateManager = savedTemplates; game = savedGame;
    Object::mObjectManager = savedObjectOwner;
    io::fileManager = savedFiles; io::mainConsole = savedConsole;
}
}
#endif
