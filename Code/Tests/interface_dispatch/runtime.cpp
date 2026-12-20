// [TEMP] [CHOSEN, not recovered] Content-free dedicated dispatch fixtures.
// Calls production methods with shared-interface observers; no game is initialized.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <csignal>
#include <execinfo.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../../BF2/AI/AIInterface/BFKnowledge/DebugRenderer.h"
#include "../../BF2/AI/AIInterface/SingletonServer.h"
#include "../../BF2/Core/ClassManager.h"
#include "../../BF2/Core/EventManager.h"
#include "../../BF2/Core/Ids.h"
#include "../../BF2/Core/System.h"
#include "../../BF2/Game/GameLogic/GameLogic.h"
#include "../../BF2/Game/Objects/Fx/Particle.h"
#include "../../BF2/Game/Objects/Fx/ParticleTemplate.h"
#include "../../BF2/Game/Objects/Projectiles/GenericProjectile.h"
#include "../../BF2/Game/Objects/Projectiles/GenericProjectileTemplate.h"
#include "../../BF2/Game/Objects/ObjectLayoutAccess.h"
#include "../../BF2/Geom/GeometryInstanceData.h"
#include "../../BF2/Geom/IGeometryTemplate.h"
#include "../../BF2/Geom/IScaleable.h"
#include "../../BF2/GeomMisc/DebugTextWriter.h"
#include "../../BF2/IO/Input/PlayerInput.h"
#include "../../BF2/Physics/MaterialManager.h"
#include "../../BF2/Physics/PhysicsNodeManager.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Physics/StaticPhysicsNode.h"
#include "../../BF2/Scene/Object/BinTreeCuller.h"
#include "../../BF2/Scene/Object/QuadTreeCuller.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
#include "../../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../BF2/Scene/Object/WorldObjTemplPortal/PortalManager.h"
#include "../../BF2/Scene/Object/WorldObjTemplPortal/Sector.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {
extern IBase* materialManager;
extern ResponsePhysicsManager* responsePhysicsManager;
extern PhysicsNodeManager* physicsNodeManager;
}
} }
using namespace dice::hfe;
using namespace dice::hfe::world;

namespace fixture {
int failures;
std::string calls;
void check(bool ok, const char* label)
{
    if (!ok) { ++failures; std::fprintf(stderr, "FAIL: %s\n", label); }
}
[[noreturn]] void unexpected()
{
    std::fputs("unexpected fixture operation\n", stderr);
    std::abort();
}
bool same(const Vec3& a, const Vec3& b)
{
    return std::fabs(a.x-b.x) < 0.00001f && std::fabs(a.y-b.y) < 0.00001f
        && std::fabs(a.z-b.z) < 0.00001f;
}
void fault(int signal)
{
    void* frames[24];
    const int count = backtrace(frames, 24);
    backtrace_symbols_fd(frames, count, STDERR_FILENO);
    std::_Exit(128 + signal);
}

struct Text : geom::IDebugTextWriter
{
    int screens = 0, worlds = 0;
    const std::vector<std::string>* expected = nullptr;
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned) const override { unexpected(); }
    bool setFont(const std::string&) override { unexpected(); }
    bool isEnabled() const override { unexpected(); }
    void setEnabled(bool) override { unexpected(); }
    unsigned getColour() const override { unexpected(); }
    void setColour(unsigned) override { unexpected(); }
    void queueWorldGroupColoured(const Vec3& at, unsigned colour,
            const std::vector<std::string>& lines, int spacing, int alignment, int bottom) override
    {
        ++worlds;
        check(same(at, Vec3{2,3,4}) && colour == 0x87654321u && &lines == expected,
              "world text arguments reach the shared writer");
        check(spacing == 19 && alignment == 0 && bottom == 1, "world text layout arguments");
    }
    void queueWorldTextColoured(const Vec3&, unsigned, const std::string&, int) override { unexpected(); }
    void queueGroupColoured(int x, int y, unsigned colour, const std::vector<std::string>& lines,
                            int spacing, int alignment, int bottom) override
    {
        ++screens;
        check(x == -2 && y == 7 && colour == 0x12345678u && &lines == expected,
              "screen text arguments reach the shared writer");
        check(spacing == 13 && alignment == 1 && bottom == 0, "screen text layout arguments");
    }
    void queueTextColoured(int, int, unsigned, const std::string&, int) override { unexpected(); }
    void queueWorldGroup(const Vec3&, const std::vector<std::string>&, int, int, int) override { unexpected(); }
    void queueWorldText(const Vec3&, const std::string&, int) override { unexpected(); }
    void queueGroup(int, int, const std::vector<std::string>&, int, int, int) override { unexpected(); }
    void queueText(int, int, const std::string&, int) override { unexpected(); }
    void draw() override { unexpected(); }
    void clear() override { unexpected(); }
};

struct Scale : geom::IScaleable
{
    Vec3 value = {1,1,1};
    int writes = 0;
    mutable int reads = 0;
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned) const override { unexpected(); }
    void setScale(const Vec3& scale) override { ++writes; value = scale; calls += 'S'; }
    const Vec3& getScale() const override { ++reads; calls += 'G'; return value; }
};

struct GeometryTemplate : geom::IGeometryTemplate
{
    bool loaded = true;
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned) const override { unexpected(); }
    unsigned getClassId() const override { unexpected(); }
    void setName(const std::string&) override { unexpected(); }
    const std::string& getName() const override { unexpected(); }
    void setPath(const std::string&) override { unexpected(); }
    const std::string& getPath() const override { unexpected(); }
    void* createInstance() override { unexpected(); }
    bool isLoaded() const override { calls += 'L'; return loaded; }
    bool load() override { unexpected(); }
    void setLodDistance(int, int, float) override { unexpected(); }
    float getLodDistance(int, int) override { unexpected(); }
    void setMaterialValue(int, int, unsigned char, float) override { unexpected(); }
    float getMaterialValue(int, int, unsigned char) override { unexpected(); }
    void slot_0x40(int, int, int, int) override { unexpected(); }
    float slot_0x44(int, int, int) override { unexpected(); }
    void slot_0x48(int) override { unexpected(); }
    bool slot_0x4C() override { unexpected(); }
    bool isWater() const override { unexpected(); }
    unsigned getMemoryUsage(int) override { unexpected(); }
    int getPrimitiveCount(int, int, int) override { unexpected(); }
    int getVertexCount(int, int, int) override { unexpected(); }
    void setDoNotGenerateLightmaps(bool) override { unexpected(); }
    bool getDoNotGenerateLightmaps() const override { unexpected(); }
    void setLightmapOverride(bool) override { unexpected(); }
    bool getLightmapOverride() const override { unexpected(); }
    void setLightmapSize(int, int, int) override { unexpected(); }
    int getLightmapSize(int, int) override { unexpected(); }
    void setCompressVertexData(bool) override { unexpected(); }
    bool getCompressVertexData() const override { unexpected(); }
    void slot_0x80(int) override { unexpected(); }
    bool slot_0x84() override { unexpected(); }
    void setMaxTextureRepeat(int) override { unexpected(); }
    int getMaxTextureRepeat() const override { unexpected(); }
    void slot_0x90(int) override { unexpected(); }
    bool slot_0x94() override { unexpected(); }
    void slot_0x98(int) override { unexpected(); }
    bool slot_0x9C() override { unexpected(); }
    int getMaterialCount(unsigned) override { unexpected(); }
    int getLodPrimitiveCount(unsigned) override { unexpected(); }
    Vec3* decompressPosition(Vec3*, const Vec3*) override { unexpected(); }
    void releaseDeviceResources() override { unexpected(); }
};

// Model only the existing geometry prefix and the three operations used here.
// The queried Scale is a separate object: using the geometry pointer as the face fails.
struct Geometry : geom::GeometryInstanceData
{
    void* entries[63];
    Scale scale;
    GeometryTemplate definition;
    bool supportsScale = true;
    int queries = 0, opacityWrites = 0;
    Geometry() : GeometryInstanceData(entries)
    {
        for (auto& entry : entries) entry = reinterpret_cast<void*>(&unexpected);
        entries[3] = reinterpret_cast<void*>(&query);
        entries[15] = reinterpret_cast<void*>(&getTemplate); // dedicated ELF +0x3C
        entries[62] = reinterpret_cast<void*>(&opacity);    // dedicated ELF +0xF8
    }
    static void* query(Geometry* self, unsigned iid)
    {
        check(iid == geom::IID_IScaleable, "scale query IID");
        ++self->queries; calls += 'Q';
        return self->supportsScale ? &self->scale : nullptr;
    }
    static geom::IGeometryTemplate* getTemplate(Geometry* self)
    { calls += 'T'; return &self->definition; }
    static void opacity(Geometry* self, float alpha)
    { ++self->opacityWrites; check(alpha == 1, "particle opacity follows scale"); calls += 'O'; }
};

struct Classes : ClassManager
{
    IBase* createInstance(unsigned cid, unsigned iid, IBase* outer) override
    {
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        unexpected();
    }
};
struct Objects : ObjectManager
{
    int messages = 0;
    void postMessage(IObject*, TemplateMessage id, float) override
    { check(int(id) == 29, "particle/projectile lifetime message"); ++messages; }
};

// No game rules participate in these checks; only the launch authority query is used.
struct Logic : GameLogic
{
    bool isServer() const override { return true; }
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned) const override { unexpected(); }
    void runNextLevel() override { unexpected(); }
    void setNextLevel(int) override { unexpected(); }
    bool selectKitAndUnlockLevel(IPlayer*, int, int) override { unexpected(); }
    void setTicketState(unsigned, int) override { unexpected(); }
    int getTicketState(unsigned) override { unexpected(); }
    void setDefaultNumberOfTickets(unsigned, unsigned) override { unexpected(); }
    unsigned getDefaultNumberOfTickets(unsigned) override { unexpected(); }
    void setDefaultNumberOfTicketsEx(unsigned, unsigned, unsigned) override { unexpected(); }
    unsigned getDefaultNumberOfTicketsEx(unsigned, unsigned) override { unexpected(); }
    void setDefaultTimeToNextAIWave(float) override { unexpected(); }
    float getDefaultTimeToNextAIWave() override { unexpected(); }
    void setTicketLossAtEndPerMin(float) override { unexpected(); }
    float getTicketLossAtEndPerMin() override { unexpected(); }
    void setTicketLossPerMin(unsigned, float) override { unexpected(); }
    float getTicketLossPerMin(unsigned) override { unexpected(); }
    void playEffect(Vec3, const IObjectTemplate*, Vec3) override { unexpected(); }
    bool handleCollisionForProjectile(IObject*, IObject*, const Vec3&, const Vec3&, const Vec3&,
            int, int, CollisionFaceInfo*, CollisionFaceInfo*) override { unexpected(); }
    bool handleCollisionForReplenisher(bool, IObject*, IObject*, const Vec3&, const Vec3&, const Vec3&,
            int, int) override { unexpected(); }
    bool handleCollisionForResurrecter(IObject*, IObject*, float, float, const Vec3&, const Vec3&,
            const Vec3&, int, int) override { unexpected(); }
    void handleCollision(IObject*, IObject*, const Vec3&, const Vec3&, const Vec3&,
            int, int, CollisionFaceInfo*, CollisionFaceInfo*) override { unexpected(); }
    const std::vector<dice::hfe::world::IObject*>& spawnMultipleObjects(const IObjectTemplate*, int) override { unexpected(); }
    IObject* spawnObject(const std::string&, Vec3, Vec3, int) override { unexpected(); }
    IObject* spawnObject(const IObjectTemplate*, Vec3, Vec3, int) override { unexpected(); }
    void checkPlayerTriggers(IPlayer*, IObject*, io::PlayerInput, bool) override { unexpected(); }
    void toggleLocalFreeCamera() override { unexpected(); }
    TicketHistory& getTicketHistory() override { unexpected(); }
    void setTicketHistory(const TicketHistory&) override { unexpected(); }
};

struct ParticleDefinition : ParticleTemplate
{
    // This fixture has geometry but no simulation; leave the real object's node fields null.
    void setPhysicsNodeComponent(IObject*) const override {}
    void setResponsePhysicsComponent(IObject*) const override {}
};
struct CullerObjectFixture : Object
{
    CullerObjectFixture() : Object(nullptr) {}
    float getVisualBoundingRadius() const override { return 2; }
    // Observe the culler's dirty-bounds request without running Object's lifecycle.
    void updateFlags(unsigned set, unsigned clear) override
    {
        check(set == 0x40000u && clear == 0, "culler requests dirty visual bounds");
        object_detail::LayoutAccess::flags(this) |= set;
    }
};

// Synthetic provider of the caller-proven portal prefix only. This is not a
// recovered IPortalCollider declaration: its provider and full interface remain unknown.
struct Collider : IBase
{
    const Mat4* expectedTransform = nullptr;
    const Vec3* expectedFrom = nullptr;
    const Vec3* expectedTo = nullptr;
    bool hit = true, expectedTwoSided = false;
    int count = 0;
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned) const override { unexpected(); }
    virtual bool intersect(int* id, Vec3* normal, Vec3* position, float* distance,
            const Mat4* transform, const Vec3* from, const Vec3* to, bool twoSided)
    {
        ++count; calls += 'C';
        check(transform == expectedTransform && from == expectedFrom && to == expectedTo,
              "portal adapter forwards original input addresses and receiver");
        check(twoSided == expectedTwoSided, "portal two-sided argument");
        *id = 37; *normal = Vec3{0,1,0}; *position = Vec3{2,3,4}; *distance = 5;
        return hit;
    }
};
struct PortalMesh : IBase
{
    Collider collider;
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned iid) const override
    {
        check(iid == geom::IID_IPortalCollider, "portal collider IID"); calls += 'Q';
        return const_cast<Collider*>(&collider);
    }
};
struct PortalObject : Object
{
    PortalMesh mesh;
    Sector sector;
    bool hasMesh = true;
    PortalObject() : Object(nullptr) {}
    IBase* queryComponent(unsigned cid, unsigned iid) override
    {
        if (cid == geom::IID_IGeometry && iid == geom::IID_IPortalMesh)
        { calls += 'M'; return hasMesh ? &mesh : nullptr; }
        check(cid == IID_ISector && iid == IID_ISector, "sector query");
        calls += 'S'; return &sector;
    }
    const Mat4& getAbsoluteTransformation() const override
    { calls += 'T'; return Object::getAbsoluteTransformation(); }
};

void textCase()
{
    Text writer;
    ai::RenderSingletonServer::m_debugTextWriter = &writer;
    const std::vector<std::string> lines = {"first", "second"}; writer.expected = &lines;
    ai::DebugRenderer renderer;
    renderer.drawScreenText(Vec2{-2.75f,7.9f}, lines, 13, 0x12345678u,
        static_cast<ai::AITextAlignmentX>(1), static_cast<ai::AITextAlignmentY>(0));
    renderer.draw3dText(Vec3{2,3,4}, lines, 19, 0x87654321u,
        static_cast<ai::AITextAlignmentX>(0), static_cast<ai::AITextAlignmentY>(2));
    check(writer.screens == 1 && writer.worlds == 1, "both production text methods dispatch");
    ai::RenderSingletonServer::m_debugTextWriter = nullptr;
}
void particleCase()
{
    auto* definition = new ParticleDefinition();
    definition->m_size.value = 2;
    definition->m_sizeModifier = Vec3{2,-1,3};
    auto* particle = new Particle(definition);
    Geometry geometry;
    object_detail::LayoutAccess::geometry(particle) = &geometry;
    calls.clear(); particle->Particle::handleUpdate(0,0);
    check(calls == "QSO" && same(geometry.scale.value, Vec3{4,1,6}),
          "particle size reaches queried shared scale face before opacity");
    calls.clear(); particle->Particle::handleUpdate(0,0);
    check(calls == "SO" && geometry.queries == 1 && geometry.scale.writes == 2,
          "particle reuses cached shared face");
    object_detail::LayoutAccess::flags(particle) |= 0x02000000u;
    calls.clear(); particle->Particle::handleUpdate(0,0);
    check(calls.empty(), "particle skip flag suppresses scale and opacity");
}
void projectileCase()
{
    auto* definition = new GenericProjectileTemplate();
    definition->m_tracerScaler = 1; definition->m_tracerSizeModifier = 2;
    definition->m_minTracerScaler = 3; definition->m_maxTracerScaler = 9;
    Geometry geometry;
    definition->m_tracerTemplate = reinterpret_cast<IObjectTemplate*>(&geometry.definition);
    auto* projectile = new GenericProjectile(definition);
    object_detail::LayoutAccess::geometry(projectile) = &geometry;
    projectile->GenericProjectile::activate();
    check(geometry.scale.writes == 1 && same(geometry.scale.value, Vec3{2,2,6}),
          "activation scale reaches queried shared face");
    object_detail::LayoutAccess::physicsNode(projectile) = new StaticPhysicsNode();
    calls.clear(); projectile->updateTracer();
    check(calls == "TQS" && geometry.scale.writes == 2 && same(geometry.scale.value, Vec3{2,2,12}),
          "tracer update uses shared scale setter with averaged length");
    geometry.supportsScale = false;
    projectile->updateTracer();
    check(geometry.scale.writes == 2, "missing tracer scale face skips write");
}
void cullerCase()
{
    Geometry geometry;
    const Vec3 scales[] = {{1,1,1}, {2,1,1}, {1,2,1}, {1,1,2}};
    for (const Vec3& scale : scales)
    {
        auto* object = new CullerObjectFixture();
        object_detail::LayoutAccess::geometry(object) = &geometry;
        object_detail::LayoutAccess::flags(object) = 0;
        geometry.scale.value = scale; calls.clear();
        objectManager->addObjectToCuller(object);
        check(calls == "TLQG" && object->getGridCullerObject(), "culler insertion reads shared scale face");
        check(bool(object->getFlags() & 0x40000u) == !same(scale, Vec3{1,1,1}),
              "culler dirties bounds for each nonidentity component");
    }
    check(geometry.scale.reads == 4, "one scale getter per insertion");
}
void portalCase()
{
    PortalManager manager;
    // Retain the live object until child exit; Object's destructor requires its
    // full destroyed-object lifecycle, which this dispatch fixture does not run.
    PortalObject& object = *new PortalObject();
    std::list<PortalManager::PortalCollision*> collisions;
    const Vec3 from = {1,2,3}, to = {4,5,6};
    Collider& collider = object.mesh.collider;
    collider.expectedTransform = &object.Object::getAbsoluteTransformation();
    collider.expectedFrom = &from; collider.expectedTo = &to;
    calls.clear();
    auto* result = manager.checkAddPortalCollision(collisions, &object, from, to, false);
    check(calls == "MQSTC" && result && collisions.size() == 1 && collisions.front() == result,
          "portal query, sector, transform and collision dispatch order");
    if (result)
        check(result->portalId == 37 && same(result->intersectionNormal, Vec3{0,1,0})
            && same(result->intersectionPosition, Vec3{2,3,4}) && result->distance == 5
            && result->portalObject == &object && result->sector == &object.sector,
            "portal output addresses populate the collision record");
    collider.hit = false; collider.expectedTwoSided = true;
    check(!manager.checkAddPortalCollision(collisions, &object, from, to, true)
          && collisions.size() == 1 && collider.count == 2, "portal miss does not append a record");
    object.hasMesh = false;
    check(!manager.checkAddPortalCollision(collisions, &object, from, to, true)
          && collider.count == 2, "absent portal mesh skips collider");
    for (auto* collision : collisions) delete collision;
}

void initialize()
{
    g_system = new System(); eventManager = new EventManager(); classManager = new Classes();
    objectTemplateManager = new ObjectTemplateManager();
    objectManager = new Objects(); gameLogic = new Logic();
    responsePhysicsManager = new ResponsePhysicsManager();
    physicsNodeManager = new PhysicsNodeManager();
    auto* materials = new MaterialManager(); materialManager = materials;
    materials->setAttMaterial(0);
}
}

// GNU ld redirects libc's entry call only. Production main is linked but never run.
extern "C" int __wrap_main(int argc, char** argv)
{
    using namespace fixture;
    const char* names[] = {"text", "particle", "projectile", "culler", "portal"};
    void (*cases[])() = {textCase, particleCase, projectileCase, cullerCase, portalCase};
    int failed = 0, selected = 0;
    for (unsigned i = 0; i < 5; ++i)
    {
        if (argc > 1 && std::string(argv[1]) != names[i]) continue;
        ++selected;
        std::fflush(nullptr);
        const pid_t child = fork();
        if (child == 0)
        {
            const rlimit noCore = {0,0}; setrlimit(RLIMIT_CORE, &noCore);
            std::signal(SIGSEGV, fault); std::signal(SIGABRT, fault);
            initialize(); cases[i]();
            std::fflush(nullptr); std::_Exit(failures ? 1 : 0);
        }
        int status = 0;
        const bool ok = child > 0 && waitpid(child, &status, 0) == child
            && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        std::printf("%s DEDICATED=%d %s (status=%d)\n", ok ? "PASS" : "FAIL", DEDICATED, names[i], status);
        if (!ok) ++failed;
    }
    return !selected || failed ? 1 : 0;
}
