// [TEMP] [CHOSEN, not recovered] Content-free fixtures for tool administration.
// The layer transitions, include text and sample angles follow the original ia-32 server.
#include "Scene/Object/ToolObject/ObjectTemplateAdm.h"
#include "Scene/Object/ObjectManager.h"
#include "Scene/Object/BinTreeCuller.h"
#include "Scene/Object/QuadTreeCuller.h"
#include "Game/Objects/ObjectTemplate.h"
#include "Core/ClassManager.h"
#include "IO/File/FileManager.h"
#include "IO/File/File.h"
#include "IO/Stream/MemStream.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <sstream>

namespace dice { namespace hfe { namespace tool {
void addFile(const std::string&, io::File&);
} } }

using namespace dice::hfe;
void toolTemplateAdminChecks(void (*check)(bool, const char*));
namespace {
int failures = 0, checks = 0;
void check(bool result, const char* message)
{
    ++checks;
    if (!result) { ++failures; std::fprintf(stderr, "FAIL: %s\n", message); }
}

// [TEMP] Supplies actual culler factories without initializing modules or game content.
class CullerFactories : public ClassManager
{
public:
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        if (cid == world::CID_BinTreeCuller) return world::BinTreeCuller::create(iid, outer);
        if (cid == world::CID_QuadTreeCuller) return world::QuadTreeCuller::create(iid, outer);
        throw std::runtime_error("unexpected class request");
    }
};

// [TEMP] Named scripts and a pre-sized memory destination exercise the real File parser.
class ScriptFiles : public io::FileManager
{
public:
    std::map<std::string, std::string> scripts;
    io::MemStream* output = nullptr;
    int opens = 0;
    std::string lastWritePath;
    ~ScriptFiles() { if (output) output->release(); }
    io::IStream* open(const std::string& name, io::FileMode mode, io::FileAccess access, unsigned int flags) override
    {
        ++opens;
        check(flags == 0, "script file flags");
        if (static_cast<int>(mode) == 0)
        {
            lastWritePath = name;
            check(static_cast<int>(mode) == 0 && static_cast<int>(access) == 2, "destination open mode");
            if (output) output->release();
            output = new io::MemStream;
            output->setMaxSize(16384);
            output->addRef();
            return static_cast<io::IMemStream*>(output);
        }
        check(static_cast<int>(mode) == 2 && static_cast<int>(access) == 0, "source open mode");
        auto it = scripts.find(name);
        if (it == scripts.end()) return nullptr;
        auto* stream = new io::MemStream;
        stream->setMaxSize(static_cast<unsigned int>(it->second.size() + 1));
        stream->write(it->second.data(), static_cast<unsigned int>(it->second.size()));
        stream->seek(io::SEEKORIGIN_BEGIN, 0);
        return static_cast<io::IMemStream*>(stream);
    }
    int findFiles(const std::string& path, bool recursive, std::list<io::FileInfo>& out) override
    {
        check(recursive, "asset listings recurse");
        out.clear();
        io::FileInfo file = {};
        file.name = path == "mesh/" ? "mesh/tree.sm" : "texture/tree.dds";
        out.push_back(file);
        return 1;
    }
    std::string text() const
    {
        return output->getSize() ? std::string(static_cast<const char*>(output->getPtr()), output->getSize()) : std::string();
    }
};

// [TEMP] Only template identity, flags and script text participate in these writer checks.
class ScriptTemplate : public world::ObjectTemplate
{
public:
    int refs = 1, writes = 0;
    mutable int classQueries = 0;
    unsigned int classId = 0;
    void addRef() override { ++refs; }
    int getRef() override { return refs; }
    int release() override { return --refs; }
    void* queryInterface(unsigned int iid) const override
    {
        if (iid == io::IID_IConsoleSaveable)
            return static_cast<io::IConsoleSaveable*>(const_cast<ScriptTemplate*>(this));
        if (iid == IID_IBase || iid == world::IID_IObjectTemplate)
            return static_cast<world::IObjectTemplate*>(const_cast<ScriptTemplate*>(this));
        return nullptr;
    }
    unsigned int getClassID() const override { ++classQueries; return classId; }
    world::IObject* createObject() const override { throw std::runtime_error("unexpected object creation"); }
    bool makeScript(io::IStream* stream) override
    {
        ++writes;
        const std::string script = "fixture.script\n";
        stream->write(script.data(), static_cast<unsigned int>(script.size()));
        return false;
    }
};

void layers()
{
    check(tool::ObjectTemplateAdm::mActiveLayer == "None" &&
          tool::ObjectTemplateAdm::mActiveLayerId == -1, "initial active layer sentinel");
    check(tool::ObjectTemplateAdm::mDefaultSaveObjectFile == "level/Objects.con" &&
          tool::ObjectTemplateAdm::mDefaultSaveObjectTemplateFile == "object/ObjectTemplates.con",
          "default save paths");
    tool::ObjectTemplateAdm admin;
    tool::ObjectTemplateAdm::mActiveLayer.clear();
    tool::ObjectTemplateAdm::mActiveLayerId = -1;
    check(admin.listLayers() == "0 main \n", "default visible layer and inactive cursor");
    check(admin.getLayerId("main") == 0 && admin.getLayerId("MAIN") == -1, "case-sensitive layer names");
    check(admin.getLayerId("") == 1, "empty name finds first unused slot");
    std::string name = "unchanged";
    check(!admin.getLayerName(-1, name) && name == "unchanged", "negative index preserves output");
    check(!admin.getLayerName(128, name) && name == "unchanged", "upper bound preserves output");
    check(admin.getLayerName(127, name) && name.empty(), "unused valid slot returns empty name");
    admin.createNewLayer("one");
    admin.createNewLayer("two");
    check(tool::ObjectTemplateAdm::mActiveLayerId == 2, "creation activates first free slot");
    admin.hideLayer("two");
    check(admin.listLayers() == "0 main \n1 one \n2 two is hidden is active\n", "layer listing whitespace and state");
    admin.activateNextLayer();
    check(tool::ObjectTemplateAdm::mActiveLayerId == 0, "next layer wraps");
    admin.activateNextLayer();
    admin.activateNextLayer();
    check(tool::ObjectTemplateAdm::mActiveLayerId == 2, "next layer includes hidden slots");
    admin.renameLayer("renamed", "two");
    check(admin.getLayerId("renamed") == 2 && tool::ObjectTemplateAdm::mActiveLayer == "two", "rename argument order and stale cursor");
    admin.removeLayer("renamed");
    check(admin.isLayerHidden(2) && tool::ObjectTemplateAdm::mActiveLayerId == 2, "removal preserves hidden flag and cursor");
    admin.setActiveLayerId(2);
    check(tool::ObjectTemplateAdm::mActiveLayer == "two", "index selection refuses empty slots");
    admin.setActiveLayer("");
    check(tool::ObjectTemplateAdm::mActiveLayerId == 2 && tool::ObjectTemplateAdm::mActiveLayer.empty(), "name selection accepts empty slot");
    admin.createNewLayer("replacement");
    check(!admin.isLayerHidden(2), "reusing slot clears hidden flag");
    admin.hideLayer("main");
    admin.removeLayer("main");
    admin.renameLayer("other", "main");
    check(admin.getLayerId("main") == 0 && admin.isLayerHidden(0), "index zero is protected");
    admin.createNewLayer("main");
    check(admin.getLayerName(3, name) && name == "main", "creation duplicates slot-zero name");
    check(!admin.isLayerHidden(-1) && !admin.isLayerHidden(128), "hidden query bounds");
    admin.deleteAllLayers();
    check(admin.listLayers().empty() && admin.isLayerHidden(0), "clear removes names and preserves hidden flags");
    check(tool::ObjectTemplateAdm::mActiveLayerId == 3, "clear retains active index");
    for (int i = 0; i < 128; ++i) admin.createNewLayer("layer" + std::to_string(i));
    admin.createNewLayer("overflow");
    check(admin.getLayerId("overflow") == -1 && tool::ObjectTemplateAdm::mActiveLayerId == 127, "layer capacity is 128");
    const Vec3 input = {1.0f, -2.0f, 3.0f};
    const Vec3 ground = admin.getGroundPos(input), absent = admin.setObjectToGround(nullptr);
    check(ground.x == 1 && ground.y == -2 && ground.z == 3, "dedicated ground position is unchanged");
    check(absent.x == 0 && absent.y == 0 && absent.z == 0, "null object ground position");
    std::vector<std::string> files{"unchanged"};
    check(admin.addArchiveFiles("unused", files, true) == 0 && files.size() == 1, "shipped archive enumeration is inert");
    admin.saveAllEffects();
}

void scripts()
{
    ScriptFiles files;
    io::FileManager* previous = io::fileManager;
    io::fileManager = &files;
    {
        tool::ObjectTemplateAdm admin;
        check(admin.listMeshes() == "mesh/tre\n", "mesh listing removes final four characters");
        check(admin.listTextures() == "texture/tree.dds\n", "texture listing retains extension");
        files.scripts["dir/root.con"] = "REM comment\r\nalpha\r\ninclude child.con\r\nomega\r\n";
        files.scripts["dir/child.con"] = "beta\r\n";
        io::File output;
        output.open("destination", static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0);
        tool::addFile("dir/root.con", output);
        check(files.text() == "console.workingPath dir/\r\nalpha\r\r\nconsole.workingPath dir/\r\nbeta\r\r\nconsole.workingPath dir/\r\nomega\r\r\n", "include expansion preserves carriage returns and restores path");
        const int opens = files.opens;
        tool::addFile("", output);
        check(files.opens == opens, "empty include path does not open a file");
        files.scripts["blank.con"] = "\n\n\n\n\nnot reached\n";
        output.open("destination", static_cast<io::FileMode>(0), static_cast<io::FileAccess>(2), 0);
        tool::addFile("blank.con", output);
        check(files.text() == "console.workingPath \r\n", "five empty reads terminate expansion");
        files.scripts["bad.con"] = "include\n";
        bool threw = false;
        try { tool::addFile("bad.con", output); } catch (const std::out_of_range&) { threw = true; }
        check(threw, "short include preserves substr range failure");
        output.close();

        ScriptTemplate objectTemplate;
        objectTemplate.setName("vehicle");
        objectTemplate.updateFlags(1, 0);
        check(admin.saveVehicleTemplate(&objectTemplate, "ignored"), "vehicle save ignores makeScript refusal");
        std::ostringstream expected;
        expected << "rem\nrem *** " << static_cast<const void*>(static_cast<world::IObjectTemplate*>(&objectTemplate))
                 << " ***\nrem\nfixture.script\n";
        check(files.text() == expected.str(), "vehicle header contains template pointer and script");
        check(files.lastWritePath == "Objects/Vehicles/Assembly/vehicle/Objects.con", "vehicle save path");
        check(admin.saveTemporaryVehicleTemplate(&objectTemplate, "ignored") &&
              files.lastWritePath == "Objects/Assembly/vehicle/Temporary.txt", "temporary vehicle path");
        check(!admin.saveTemporaryVehicleTemplate(nullptr, "ignored"), "temporary vehicle null guard");
        objectTemplate.updateFlags(0x10, 0);
        const int writes = objectTemplate.writes;
        check(admin.saveVehicleTemplate(&objectTemplate, "ignored") && files.text().empty() &&
              objectTemplate.writes == writes, "flag sixteen suppresses vehicle script");
        objectTemplate.updateFlags(0, 1);
        const int beforeOpen = files.opens;
        check(!admin.saveVehicleTemplate(&objectTemplate, "ignored") && files.opens == beforeOpen,
              "non-separate vehicle does not open output");
        const unsigned int ids[] = {0x9481, 0x9478, 0x9476, 0x9474, 0x9484, 0x9485, 0x9486, 0x9483, 0x12345};
        const int categories[] = {1, 1, 1, 0, 0, 0, 0, 1, 0};
        for (int i = 0; i < 9; ++i)
        {
            objectTemplate.classId = ids[i];
            objectTemplate.classQueries = 0;
            check(admin.getTemplateCategory(&objectTemplate) == categories[i] && objectTemplate.classQueries == i + 1,
                  "template category retains repeated virtual queries");
        }
        check(admin.saveFolderToArchive("unused", true, true) == 0 && files.opens == beforeOpen,
              "archive writer takes shipped zero-enumeration refusal");
    }
    io::fileManager = previous;
}

void sampling()
{
    CullerFactories factories;
    ClassManager* previous = classManager;
    classManager = &factories;
    {
        world::ObjectManager manager;
        check(manager.getObjectIntensity(nullptr) == 0.0f, "dedicated intensity is zero");
        Vec3 direction = {0, 0, 1}, origin = {2, 3, 4};
        std::vector<Vec3> points{{7, 8, 9}};
        manager.getSamplePoints(direction, origin, 10, points);
        check(points.size() == 6 && points[0].x == 7, "sampling appends five points");
        const float angles[] = {-22.5f, -13.5f, -4.5f, 4.5f, 13.5f};
        for (int i = 0; i < 5; ++i)
        {
            const double angle = angles[i] * 3.14159265358979323846 / 180.0;
            check(std::fabs(points[i + 1].x - (2 + 11 * std::sin(angle))) < 0.00002 &&
                  std::fabs(points[i + 1].y - 3) < 0.00002 &&
                  std::fabs(points[i + 1].z - (4 + 11 * std::cos(angle))) < 0.00002,
                  "sample fan position and angle order");
        }
        check(direction.x == 0 && direction.z == 1 && origin.x == 2, "sample inputs remain unchanged");
        points.clear();
        manager.getSamplePoints(direction, origin, 0, points);
        check(points.size() == 5 && points[4].x == origin.x && points[4].z == origin.z, "zero-distance sample fan");
    }
    classManager = previous;
}
}

int main()
{
    layers();
    scripts();
    sampling();
    toolTemplateAdminChecks(check);
    std::printf("tool object checks: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
