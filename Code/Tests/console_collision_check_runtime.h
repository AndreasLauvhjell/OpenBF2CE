// [TEMP] [CHOSEN, not recovered] CollisionCheck fixture: three triangles share one
// edge. Observe the real console/checker calls without AI registration or a game.
#ifndef TESTS_CONSOLE_COLLISION_CHECK_RUNTIME_H
#define TESTS_CONSOLE_COLLISION_CHECK_RUNTIME_H
#include "../BF2/Physics/CollisionMesh.h"
#include "../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../BF2/AI/AIDLL/AI/DrawPrimitives/DPManager.h"
#include <csignal>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

// [TEMP] The fixture models only the creator's virtual calls. Its AIDLL-owned
// registration lifecycle is outside this executable and outside this check.
namespace dice { namespace hfe { namespace ai {
IDPStaticCreator::IDPStaticCreator() {}
IDPStaticCreator::~IDPStaticCreator() {}
} } }

namespace console_collision_check {
using namespace dice::hfe;
struct Observation
{
    int reads[8], readCount, lines, texts;
    Vec3 a, b, label;
    float duration, width;
    unsigned colour;
    bool clearedMap, correctName, skippedOutput;
};
struct Mesh : world::CollisionMesh
{
    Observation& observed;
    bool present = true;
    explicit Mesh(Observation& value) : CollisionMesh(static_cast<world::CollisionMeshTemplate*>(nullptr)), observed(value) {}
    world::CollisionFace faces[3] = {{0,1,2,0}, {1,0,3,0}, {0,1,4,0}};
    Vec3 vertices[5] = {{0,-2,0}, {1,-3,0}, {0,-4,1}, {0,-5,2}, {0,-6,3}};
    void read(int value) { if (observed.readCount < 8) observed.reads[observed.readCount++] = value; }
    bool hasLod(int lod) override { read(present ? 10 + lod : -10 - lod); return present; }
    int getFaceCount(int lod) override { read(20 + lod); return 3; }
    const void* getFaceVector(int lod) override { read(30 + lod); return faces; }
    const void* getVertexVector(int lod) override { read(40 + lod); return vertices; }
};
struct Object : world::Object
{
    Object(const world::ObjectTemplate* value) : world::Object(value) {}
    Mat4 transform = Mat4::getIdentity();
    Vec3 position = {10,20,30};
    const Mat4& getAbsoluteTransformation() const override { return transform; }
    const Vec3& getAbsolutePosition() const override { return position; }
};
struct Objects : world::ObjectManager
{
    std::map<unsigned int, world::IObject*> objects;
    std::map<unsigned int, world::IObject*>& getAllObjectsFromGrid() override { return objects; }
};
struct Drawer : ai::IDPStaticCreator
{
    Objects* objects;
    Observation& observed;
    Drawer(Objects* value, Observation& result) : objects(value), observed(result) {}
    ai::DPStaticLine* createStaticLine(float seconds, unsigned argb, const Vec3& from,
                                      const Vec3& to, float lineWidth) override
    {
        ++observed.lines; observed.duration = seconds; observed.colour = argb;
        observed.width = lineWidth; observed.a = from; observed.b = to;
        objects->objects.clear(); // The production checker must retain its map copy.
        return nullptr;
    }
    ai::DrawPrimitive* createStatic3dText(float, unsigned, const Vec3& at, const std::string& name,
                                       int, ai::AITextAlignmentX, ai::AITextAlignmentY) override
    {
        ++observed.texts; observed.label = at; observed.correctName = name == "collision fixture";
        observed.clearedMap = objects->objects.empty();
        return nullptr;
    }
#define UNUSED_DP(result, name, args) result name args override { std::abort(); }
    UNUSED_DP(ai::DPStaticCircle*, createStaticCircle, (float, unsigned, const Vec3&, float, const Vec3&, bool, int))
    UNUSED_DP(ai::DrawPrimitive*, createStaticLine, (float, unsigned, const std::vector<Vec3>&, float))
    UNUSED_DP(ai::DrawPrimitive*, createStatic2dText, (float, unsigned, const Vec2&, const std::string&, int, ai::AITextAlignmentX, ai::AITextAlignmentY))
    UNUSED_DP(ai::DrawPrimitive*, createStatic2dText, (float, unsigned, const Vec2&, const std::vector<std::string>&, int, ai::AITextAlignmentX, ai::AITextAlignmentY))
    UNUSED_DP(ai::DrawPrimitive*, createStatic3dText, (float, unsigned, const Vec3&, const std::vector<std::string>&, int, ai::AITextAlignmentX, ai::AITextAlignmentY))
    UNUSED_DP(ai::DrawPrimitive*, createStaticTriangle, (float, const std::vector<Vec3>&, const std::vector<unsigned>&, bool))
    UNUSED_DP(ai::DrawPrimitive*, createStaticPolygon, (float, const std::vector<Vec3>&, const std::vector<unsigned>&, bool))
    UNUSED_DP(ai::DPStaticMesh*, createStaticMesh, (float, unsigned*, Vec3*, unsigned*, int, bool))
    UNUSED_DP(ai::DPStaticMesh*, createStaticMesh, (float, unsigned*, ai::Polygon*, Vec3*, unsigned*, int, bool))
    UNUSED_DP(void, testStatics, (Mat4&))
#undef UNUSED_DP
};

template<class Check> void run(Check check)
{
    world::ObjectManager* const previousObjects = world::objectManager;
    world::ObjectManager* const previousStaticObjects = world::Object::mObjectManager;
    void* const previousDrawer = ai::CommonSingletonServer::m_iDPStaticCreator;
    char observationPath[] = "./collision-observations-XXXXXX";
    const int descriptor = mkstemp(observationPath);
    check(descriptor >= 0, "create isolated collision observation storage");
    if (descriptor < 0) return;
    const bool sized = ftruncate(descriptor, sizeof(Observation)) == 0;
    check(sized, "size collision observation storage");
    if (!sized) { close(descriptor); unlink(observationPath); return; }
    auto* observed = static_cast<Observation*>(mmap(nullptr, sizeof(Observation), PROT_READ | PROT_WRITE,
                                                  MAP_SHARED, descriptor, 0));
    close(descriptor);
    unlink(observationPath);
    check(observed != MAP_FAILED, "allocate shared collision observations");
    if (observed == MAP_FAILED) return;
    *observed = Observation{};
    auto* objects = new Objects;
    // Object construction registers with its cached manager. Keep both names
    // isolated so the later GameLogic reset cannot discover this fixture object.
    world::objectManager = objects;
    world::Object::mObjectManager = objects;
    auto* mesh = new Mesh(*observed);
    auto* objectTemplate = new world::SimpleObjectTemplate;
    objectTemplate->setName("collision fixture");
    auto* object = new Object(objectTemplate);
    object->transform.m[12] = 10; object->transform.m[13] = 20; object->transform.m[14] = 30;
    world::object_detail::LayoutAccess::collisionMesh(object) = static_cast<world::ICollisionMesh*>(mesh);
    objects->objects[1] = object;
    // [TEMP] Owner-approved retail fix, ELF 0x085820E4 -> 0x08582BFE;
    // PE 0x004806D2 / client 0x00536AD6. A missing LOD precedes the valid mesh.
    auto* missingMesh = new Mesh(*observed);
    missingMesh->present = false;
    auto* missingTemplate = new world::SimpleObjectTemplate;
    missingTemplate->setName("missing collision lod");
    auto* missingObject = new Object(missingTemplate);
    world::object_detail::LayoutAccess::collisionMesh(missingObject) = static_cast<world::ICollisionMesh*>(missingMesh);
    objects->objects[0] = missingObject;
    auto* drawer = new Drawer(objects, *observed);
    world::objectManager = objects;
    ai::CommonSingletonServer::m_iDPStaticCreator = drawer;
    ConsoleObject* const command = mainConsoleObjects->getConsoleObject("CollisionCheck", "checkStaticCollisionMeshes");
    check(command && command->isActive() && command->getMinNoArgs() == 1 && command->getMaxNoArgs() == 1,
          "CollisionCheck has its always-active, one-int binding");
    check(command && std::string(command->getObjectName()) == "CollisionCheck", "CollisionCheck preserves static object-name case");
    // ELF 0x0858236D/0x0858250F, PE 0x00480A61/0x00480B72 and client
    // 0x00536D55/0x00536E00 write an unopened File. The owner-approved retail fix
    // skips those writes. A child still catches any regression to the retail fault.
    const pid_t child = fork();
    if (child == 0)
    {
        std::signal(SIGSEGV, [](int) { _exit(77); });
        std::signal(SIGBUS, [](int) { _exit(77); });
        std::string arg("2");
        command->execute(&arg, 1);
        std::vector<std::string> lines;
        io::OldConsole* const console = io::g_executingConsole ? io::g_executingConsole : io::mainConsole;
        console->getLines(100, lines);
        std::string output;
        for (const auto& line : lines) output += line + '\n';
        observed->skippedOutput = output.find("Checking collision mesh missing collision lod on lodlevel 2") != std::string::npos
            && output.find("Skipping collision mesh: requested LOD is not available.") != std::string::npos;
        // Exercise the summary-only path as well after the callback cleared the map.
        command->execute(&arg, 1);
        _exit(0);
    }
    int status = 0;
    check(child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0,
          "CollisionCheck returns after populated and empty-map checks with an unopened report");
    check(observed->readCount == 5 && observed->reads[0] == -12 && observed->reads[1] == 12 &&
          observed->reads[2] == 22 && observed->reads[3] == 32 && observed->reads[4] == 42,
          "CollisionCheck visits the missing LOD then checks the valid mesh in query order");
    check(observed->skippedOutput, "CollisionCheck reports the skipped mesh name, LOD and reason to the console");
    check(observed->lines == 1 && observed->texts == 1 && observed->clearedMap,
          "third edge use reports once and survives a callback clearing the source map");
    check(observed->a.x == 11 && observed->a.y == 17 && observed->a.z == 30 &&
          observed->b.x == 10 && observed->b.y == 18 && observed->b.z == 30,
          "CollisionCheck transforms the two reported endpoints in edge order");
    check(observed->duration == 1000000000.0f && observed->colour == 0xffff0000u && observed->width == 0.1f,
          "CollisionCheck preserves static-line lifetime, colour and width");
    check(observed->label.x == 10 && observed->label.y == 21 && observed->label.z == 30 && observed->correctName,
          "negative vertex heights retain FLT_MIN for the object label");
    ai::CommonSingletonServer::m_iDPStaticCreator = previousDrawer;
    world::Object::mObjectManager = previousStaticObjects;
    world::objectManager = previousObjects;
    munmap(observed, sizeof(Observation));
}
} // namespace
#endif
