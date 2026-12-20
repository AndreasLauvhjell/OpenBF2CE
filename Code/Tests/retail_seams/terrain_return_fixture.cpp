// [TEMP] [CHOSEN, not recovered] Real terrain consumers with typed, content-free collaborators.
#include <cstdio>
#if !defined(_WIN32)
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "refill_player_boundary.h"
#include "member_access.h"
#include "fixture_blocks.h"
#include "../../BF2/Core/EventManager.h"
#include "../../BF2/Core/SettingsRepostitory.h"
#include "../../BF2/Game/GameServer/ServerInfo.h"
#include "../../BF2/Game/Objects/Base/Camera.h"
#include "../../BF2/Game/Objects/Base/FreeCamera.h"
#include "../../BF2/Game/Objects/CameraTemplate.h"
#include "../../BF2/Game/Objects/FreeCameraTemplate.h"
#include "../../BF2/Game/Objects/Game/OverheadCamera.h"
#include "../../BF2/Game/Objects/Game/ObjectSpawner.h"
#include "../../BF2/Game/Objects/ObjectSpawnerTemplate.h"
#include "../../BF2/Game/Objects/ObjectLayoutAccess.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Math/LocalBoundingBox.h"
#include "../../BF2/Physics/CollisionMesh.h"
#include "../../BF2/Physics/Heightmap.h"
#include "../../BF2/Physics/HeightmapCluster.h"
#include "../../BF2/Physics/PhysicsNode.h"
#include "../../BF2/Physics/ResponsePhysics.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
#include "../../BF2/Scene/Object/PlayerManager.h"
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>
#include <sys/wait.h>
#include <unistd.h>

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace dice { namespace hfe { namespace world {
extern IBase* heightmapCluster;
extern ResponsePhysicsManager* responsePhysicsManager;
} } }
namespace retail_seam { namespace access {
using DeathVector=float[3];
RETAIL_MEMBER(TerrainFollowedPlayer, FreeCamera, int, m_followedPlayerId)
RETAIL_MEMBER(DeathOrientation, FreeCamera, DeathVector, _vec260)
RETAIL_MEMBER(DeathOrientationW, FreeCamera, float, _float26C)
RETAIL_MEMBER(DeathRadius, FreeCamera, float, _dword25C)
RETAIL_MEMBER(DeathAnchor, FreeCamera, DeathVector, _vec280)
RETAIL_MEMBER(FollowOffset, FreeCamera, DeathVector, _vec1F4)
} }
namespace {
unsigned checks, failures;
void check(bool ok, const char* name)
{ ++checks; if (!ok) { ++failures; std::fprintf(stderr, "FAIL %s\n", name); } }
unsigned bits(float value) { unsigned result; std::memcpy(&result, &value, 4); return result; }
void equal(float value, float expected, const char* name)
{
    if (bits(value) != bits(expected) && !(std::isnan(value) && std::isnan(expected)))
        std::fprintf(stderr,"%s actual=%a expected=%a\n",name,value,expected);
    check(bits(value) == bits(expected) || (std::isnan(value) && std::isnan(expected)), name);
}
float followedHeight(long double height, float eye)
{
#if defined(__i386__) || defined(__x86_64__)
    float result;
    // 081E3F8F FLD1: [1,H]; 3FB2 FADDP: [H+1]; 3FB4 FLDS:
    // [eye,H+1]; 3FB7 FXCH: [H+1,eye]; 3FC3 FUCOMI;
    // 3FC5 FCMOVBE selects eye for <= or unordered; 3FC7 FSTP ST1
    // leaves [selected]; 3FD3 FSTPS rounds once and empties the stack.
    __asm__ volatile("fldt %1; fld1; faddp; flds %2; fxch %%st(1); "
        "fucomi %%st(1),%%st; fcmovbe %%st(1),%%st; fstp %%st(1); fstps %0"
        : "=m"(result) : "m"(height), "m"(eye) : "st", "st(1)", "cc");
    return result;
#else
    const long double sum = height + 1;
    return static_cast<float>(sum > eye ? sum : eye);
#endif
}
float flybyHeight(long double height, float eye)
{
#if defined(__i386__) || defined(__x86_64__)
    float result = eye;
    const float half = .5f;
    // After the height call, 081DD7FA FLDS/800 FXCH gives [H,eye].
    // 802 FADDS gives [H+0.5,eye]; 808 FUCOMI; 80A FSTP ST1
    // keeps the sum. JA selects 815 FSTS only for ordered greater;
    // 827 FSTPS spills that same live sum. The refusal pops it at 80E.
    __asm__ volatile("fldt %1; flds %2; fxch %%st(1); fadds %3; "
        "fucomi %%st(1),%%st; fstp %%st(1); jbe 1f; fsts %0; "
        "1: fstp %%st(0)"
        : "+m"(result) : "m"(height), "m"(eye), "m"(half) : "st", "st(1)", "cc");
    return result;
#else
    const long double sum = height + .5f;
    return static_cast<float>(sum > eye ? sum : eye);
#endif
}
struct Logic : CoolingLogicBoundary {
    bool isServer() const override { return true; }
    int getGameStatus() override { return 1; }
};
struct ResponseScope {
    ResponsePhysicsManager responses;
    ResponsePhysicsManager* previous = responsePhysicsManager;
    ResponseScope() { responsePhysicsManager = &responses; }
    ~ResponseScope() { responsePhysicsManager = previous; }
};
// Same node/response/culler setup as object_phase_fixture.cpp. Events are real:
// HeightmapCluster registers and unregisters itself with this borrowed manager.
struct Environment {
    retail_seam::PhysicsNodeFixture physics;
    ResponseScope responses;
    EffectBundleTemplate anchorTemplate;
    retail_seam::EffectBundleFixture anchor{&anchorTemplate};
    retail_seam::ExitGameQuery query;
    Logic logic;
    EventManager events;
    SettingsRepostitory configuration;
    IGame* oldGame = game;
    IGameLogic* oldLogic = gameLogic;
    EventManager* oldEvents = eventManager;
    SettingsRepostitory* oldSettings = settings;
    Environment() {
        query.server = false;
        game = &query; gameLogic = &logic;
        eventManager = &events; settings = &configuration;
    }
    ~Environment() {
        settings = oldSettings; eventManager = oldEvents;
        gameLogic = oldLogic; game = oldGame;
    }
};
struct Heights : HeightmapCluster {
    Heightmap grid;
    mutable std::vector<Vec3> calls;
    std::vector<long double> samples;
    long double value = 0;
    IBase* previous = heightmapCluster;
    Heights() { grid.setSize(1024, 1024); heightmapCluster = this; }
    ~Heights() { heightmapCluster = previous; }
    IHeightmap* getPrimaryHeightmap() const override { return const_cast<Heightmap*>(&grid); }
    TerrainContactHeight getHeightInWorldCoords(float x, float z) const override {
        const auto index = calls.size(); calls.push_back({x, 0, z});
        return bf2x87::wide(samples.empty() ? value : samples.at(index));
    }
    TerrainContactHeight getHeightInWorldCoords(const Vec3& p) const override
    { return getHeightInWorldCoords(p.x, p.z); }
    TerrainContactHeight getHeightAndNormalInWorldCoords(float x, float z, Vec3& n,
                                                       unsigned char& material) const override {
        n = {0,1,0}; material = 0; return getHeightInWorldCoords(x,z);
    }
    float getWaterLevelInWorldCoords(float, float) const override { return -10000; }
    float getWaterLevelInWorldCoords(const Vec3&) const override { return -10000; }
};
struct Mesh : CollisionMesh {
    LocalBoundingBox box;
    unsigned count = 0;
    Vec3 vertex{0,0,0};
    Mesh() : CollisionMesh(nullptr) { box.m_min = {0,-1,0}; box.m_max = {0,1,0}; }
    const LocalBoundingBox* getBoundingBox(int) override { return &box; }
    unsigned getVertexCount(int) override { return count; }
    const void* getVertexVector(int) override { return &vertex; }
    int getMaterialForVertex(int, int) override { return 0; }
};
struct Receiver : Camera {
    Mat4 transform = Mat4::getIdentity();
    Vec3 position{0,0,0};
    LocalBoundingBox box;
    unsigned positionWrites = 0;
    float radius = 0;
    explicit Receiver(const CameraTemplate* t) : Camera(t) { box.m_min = {0,-1,0}; box.m_max = {0,1,0}; }
    ~Receiver() {
        m_parent = nullptr;
        object_detail::LayoutAccess::physicsNode(this) = nullptr;
        object_detail::LayoutAccess::collisionMesh(this) = nullptr;
        Object::destroy(false);
    }
    const Mat4& getAbsoluteTransformation() const override { return transform; }
    const Vec3& getAbsolutePosition() const override { return position; }
    void setAbsolutePosition(const Vec3& p) override {
        ++positionWrites; position = p;
        transform.m[12] = p.x; transform.m[13] = p.y; transform.m[14] = p.z;
    }
    void setAbsoluteTransformation(const Mat4& t) override
    { transform = t; position = {t.m[12],t.m[13],t.m[14]}; }
    LocalBoundingBox* getFullBoundingBox() override { return &box; }
    float getPhysicBoundingRadius() const override { return radius; }
    void parent(IObject* object) {
        m_parent = object;
        object_detail::LayoutAccess::flags(this) &= ~0x01000000u;
        object_detail::LayoutAccess::cachedRootParent(this) = object;
    }
};
struct Spawner : ObjectSpawner {
    explicit Spawner(const ObjectSpawnerTemplate* t, Mesh* mesh) : ObjectSpawner(t) {
        m_team = 0; m_collisionMeshes[0].mesh = mesh; m_collisionMeshes[0].valid = false;
    }
    ~Spawner() { Object::destroy(false); }
};
struct NoHitObjects : ObjectManager {
    bool intersectLine(IObject*& hit, Vec3&, Vec3&, int&, const Vec3&, const Vec3&,
                       ObjectPredicator*, bool, bool, bool, bool, unsigned) override
    { hit = nullptr; return false; }
};
struct ManagerScope {
    NoHitObjects objects;
    ObjectManager* previous = objectManager;
    ObjectManager* previousCache = Object::mObjectManager;
    ManagerScope() { objectManager = Object::mObjectManager = &objects; }
    ~ManagerScope() { objectManager = previous; Object::mObjectManager = previousCache; }
};
void spawnerCases() {
    Environment environment; Heights heights; ManagerScope objects;
    ObjectSpawnerTemplate t; Spawner spawner(&t, new Mesh);
    CameraTemplate cameraTemplate; Receiver object(&cameraTemplate); Mesh mesh;
    object_detail::LayoutAccess::collisionMesh(&object) = &mesh;
    // ELF 0819031A / 0819062D compare Y-liveHeight against -bottom.
    // The terrain rounds to -1, but its live excess requires a snap.
    heights.value = std::nextafter(-1.0L, 0.0L);
    Vec3 out{9,9,9};
    check(spawner.getSnappedPosition(out), "0819032E live snap predicate");
    volatile float expected = static_cast<float>(heights.value - -1.0f);
    equal(out.y, expected, "08190340 live height minus bottom");
    spawner.snapSpawnedObject(&object);
    check(object.positionWrites == 1, "08190641 live spawned-object predicate");
    equal(object.position.y, expected, "0819064E spawned-object placement");
    heights.value = std::numeric_limits<long double>::quiet_NaN();
    object.positionWrites = 0;
    check(!spawner.getSnappedPosition(out), "0819032E unordered refuses snap");
    spawner.snapSpawnedObject(&object);
    check(object.positionWrites == 0, "08190641 unordered refuses move");
}
struct EmptySpawnGrid : ObjectManager {
    std::string* trace=nullptr;char marker='A';unsigned calls=0;
    void getObjectsFromGrid(const Vec3& centre,float radius,std::vector<IObject*>& out,ObjectPredicator* predicate) override {
        ++calls;*trace+=marker;
        check(centre.x==.13f && centre.y==.37f && centre.z==1.17f && radius==1.17f && predicate,
            "0819072A spawner grid query arguments");
        out.clear();
    }
};
struct SpawnGridObject : Camera {
    std::string* trace=nullptr;ObjectManager* replacement=nullptr;Vec3 position{.13f,.37f,1.17f};
    explicit SpawnGridObject(const CameraTemplate* settings):Camera(settings){}
    ~SpawnGridObject(){Object::destroy(false);}
    void* queryInterface(unsigned iid) const override{*trace+='Q';return Camera::queryInterface(iid);}
    float getPhysicBoundingRadius() const override{*trace+='R';return 1.17f;}
    const Vec3& getAbsolutePosition() const override{*trace+='P';objectManager=replacement;return position;}
};
void spawnerDisplacementCases() {
    Environment environment;std::string trace;EmptySpawnGrid first,second;
    first.trace=second.trace=&trace;second.marker='B';
    struct Globals {
        ObjectManager* previous=objectManager;ObjectManager* cache=Object::mObjectManager;
        explicit Globals(ObjectManager& value){objectManager=Object::mObjectManager=&value;}
        ~Globals(){objectManager=previous;Object::mObjectManager=cache;}
    } globals(first);
    CameraTemplate objectSettings;SpawnGridObject object(&objectSettings);object.trace=&trace;object.replacement=&second;
    ObjectSpawnerTemplate settings;Spawner spawner(&settings,new Mesh);
    trace.clear();spawner.moveIntersectingSoldiers(&object);
    check(trace=="QRPB" && first.calls==0 && second.calls==1,
        "08190699..0819072A PCO/radius/position order and fresh grid manager");
    // The grid is intentionally empty. No Soldier rig or collision response
    // is modeled; nonempty displacement requires separate gameplay replay.
}
struct Overhead : OverheadCamera {
    explicit Overhead(const OverheadCameraTemplate* t) : OverheadCamera(t) {}
    ~Overhead() { Object::destroy(false); }
};
struct OverheadTemplate : OverheadCameraTemplate { OverheadTemplate() { m_height = 0; } };
void overheadCases() {
    Environment environment; Heights heights;
    OverheadTemplate t; Overhead camera(&t);
    heights.samples = {0.12500001L, 3.0L, 0.00000001L, -1.0L, 0.50000003L};
    camera.pan(0,0,0);
    const Vec3 expectedCalls[] = {{0,0,0},{0,0,2},{0,0,-2},{2,0,0},{-2,0,0}};
    check(heights.calls.size() == 5, "081E8519..081E85D2 sample count");
    for (unsigned i=0; i<heights.calls.size() && i<5; ++i)
        check(heights.calls[i].x == expectedCalls[i].x && heights.calls[i].z == expectedCalls[i].z,
              "081E8519..081E85D2 sample order and coordinates");
    // 081E852D / 855C / 858B / 85BA store; the fifth add divides before 85E8.
    volatile float sum = static_cast<float>(heights.samples[0]);
    for (unsigned i=1; i<4; ++i) sum = static_cast<float>(heights.samples[i] + sum);
    volatile long double fifth = heights.samples[4] + sum;
    volatile float expected = static_cast<float>(fifth / 5.0f);
    equal(camera.getAbsolutePosition().y, expected, "081E85DD..081E85E8 final sample then division");
}
struct Node : PhysicsNode {
    Vec3 zero{0,0,0};
    IPhysicsNode* getRootNode() override { return this; }
    const Vec3& getTangentSpeed(const Vec3&) override { return zero; }
    float getHandleCollisionSpeed() const override { return 10; }
    float getFloaterMod() const override { return 0; }
};
struct Response : ResponsePhysics {
    unsigned contacts = 0;
    Vec3 relative{0,0,0};
    unsigned getCollisionGroups() const override { return 0; }
    bool hasCollisionLod(int) const override { return true; }
    void impulseOn(const Vec3& p, const Vec3&, const Vec3&, float, int, int) override
    { ++contacts; relative = p; }
    void lowerAdjustment() { m_positionalAdjusts.y = -1; }
};
void responseCases() {
    Environment environment; Heights heights;
    CameraTemplate t; Receiver object(&t); Node node; Mesh mesh; Response response;
    object.setAbsolutePosition({0,1,0}); object.positionWrites = 0;
    object_detail::LayoutAccess::physicsNode(&object) = &node;
    object_detail::LayoutAccess::collisionMesh(&object) = &mesh;
    response.setObject(&object);
    heights.value = std::nextafter(1.0L, 2.0L);
    response.checkVsTerrain(0);
    check(object.positionWrites == 1, "08369FA6..0836B020 live terrain lift");
    mesh.count = 1; response.lowerAdjustment();
    heights.value = std::nextafter(1.0L, 0.0L);
    response.checkVsTerrain(0);
    check(response.contacts == 0, "0836A9B1..0836A9BF positive live depth rejects contact");
    heights.value = std::nextafter(1.0L, 2.0L);
    response.checkVsTerrain(0);
    check(response.contacts == 1, "0836A9BF negative live depth contacts");
    volatile float expected = static_cast<float>(heights.value - 1.0f);
    equal(response.relative.y, expected, "0836AA35..0836AA4D live relative height");
}
struct ObservedPlayer : RefillPlayerBoundary {
    Receiver* receiver = nullptr;
    bool getIsAlive() const override { return true; }
    IObject* getVehicle() const override { return receiver; }
    ICameraObject* getCamera() const override { return receiver; }
    int getTracePlayerId() override { return 1; }
};
struct Players : PlayerManager {
    ObservedPlayer* player;
    PlayerManager* previous = playerManager;
    explicit Players(ObservedPlayer* p) : player(p) { playerManager = this; }
    ~Players() { playerManager = previous; }
    IPlayer* getPlayerFromId(int id) override { return id == 1 ? player : nullptr; }
};
struct Free : FreeCamera {
    IPlayer* occupant = nullptr;
    explicit Free(const FreeCameraTemplate* t) : FreeCamera(t) {}
    ~Free() { m_parent = nullptr; Object::destroy(false); }
    IPlayer* getOccupingPlayer() const override { return occupant; }
    void parent(IObject* object) {
        m_parent = object;
        object_detail::LayoutAccess::flags(this) &= ~0x01000000u;
        object_detail::LayoutAccess::cachedRootParent(this) = object;
    }
};
void freeInputCases() {
    Environment environment; Heights heights;
    ServerInfo info; info.m_block.allowFreeCam = true;
    ServerInfo* previous = serverInfo; serverInfo = &info;
    CameraTemplate rootTemplate; Receiver root(&rootTemplate);
    root.setAbsolutePosition({0,1,0}); root.positionWrites = 0;
    FreeCameraTemplate t; Free camera(&t); camera.parent(&root);
    io::PlayerInput input{};
    heights.value = (1.0L - static_cast<long double>(0.2f)) + 0x1p-61L;
    camera.handlePlayerInputDefault(nullptr,input,0,0);
    // 081E3517 FADDS, 081E351D FUCOMI, 081E352A FSTPS. Three
    // movement writes (081E296F/081E2A15/081E2E68) precede the clamp at 081E353F.
    check(root.positionWrites == 4, "081E351D live free-camera clearance comparison");
    volatile long double sum = heights.value + 0.2f;
    volatile float expected = static_cast<float>(sum);
    equal(root.position.y, expected, "081E352A free-camera clearance store");
    serverInfo = previous;
}
void freeViewCases(bool death) {
    Environment environment; Heights heights;
    CameraTemplate rootTemplate; Receiver root(&rootTemplate);
    ObservedPlayer player; player.receiver = &root; Players players(&player);
    FreeCameraTemplate t;
    for (long double height : {2.00000000000001L, -100.0L, std::numeric_limits<long double>::quiet_NaN()}) {
        Free camera(&t); camera.occupant = &player;
        camera.*member(retail_seam::access::TerrainFollowedPlayer{}) = 1;
        // Keep eye and target horizontally separated. A vertical view returns
        // before translation in calcLookAtMatrix (083B73B3 -> 083B7595).
        if (!death) (camera.*member(retail_seam::access::FollowOffset{}))[0] = 1;
        heights.value = height; heights.calls.clear();
        const Mat4& result = death ? camera.getTransformationDeath(0) : camera.getTransformationFollowPlayer(0);
        // 081E44A0 / 081E3FB2 add at extended width. Death selects the
        // ground on unordered (081E44AF..B1); follow retains the eye.
        volatile long double sum = height + 0.8f;
        const float expected = death ? static_cast<float>(0 > sum ? 0.0L : sum) : followedHeight(height, 0);
        check(heights.calls.size() == 1, "081E448B / 081E3F88 one terrain query");
        equal(result.m[13], expected, death ? "081E44C1 death-camera height" : "081E3FD3 followed-camera height");
    }
    if (!death) {
        Free camera(&t); camera.occupant = &player;
        camera.*member(retail_seam::access::TerrainFollowedPlayer{}) = 1;
        heights.value = 2.00000000000001L; heights.calls.clear();
        const Mat4& result = camera.getTransformationFollowPlayer(0);
        // H+1 rounds to 3 at 081E3FD3. Eye=(0,3,0), target=(0,0,0):
        // 083B72A8..DA forms (0,-3,0), its squared norm is 9, FSQRT
        // gives 3, and 734F..7373 normalizes to (0,-1,0). The up dot
        // at 7376..7391 is -1; |dot-1|=2 refuses 73A0, |dot+1|=0
        // takes 73B3 to 7595. Translation initialized to zero at 728D..
        // 7293 is never written. The clamp's stored 3 is not output Y.
        equal(result.m[13], 0, "083B73B3 parallel followed view returns before translation");
    }
}
void freeDeathCases() { freeViewCases(true); }
void freeDeathStateCases() {
    Environment environment;Heights heights;heights.value=-100;
    CameraTemplate rootTemplate;Receiver root(&rootTemplate);
    ObservedPlayer player;player.receiver=&root;Players players(&player);
    FreeCameraTemplate settings;
    for(bool tiny:{false,true}) {
        Free camera(&settings);camera.occupant=&player;
        auto& orientation=camera.*member(retail_seam::access::DeathOrientation{});
        orientation[0]=tiny?0x1p-149f:0;orientation[1]=orientation[2]=0;
        camera.*member(retail_seam::access::DeathOrientationW{})=.37f;
        camera.*member(retail_seam::access::DeathRadius{})=3.25f;
        heights.calls.clear();camera.getTransformationDeath(0);
        // 081E4123 compares the live squared sum: the smallest float
        // direction is positive here even though its float square is zero.
        equal(camera.*member(retail_seam::access::DeathRadius{}),tiny?3.25f:.5f,"081E4127 death first-frame branch");
        check(heights.calls.size()==1,"081E448B one death-state height query");
        if(!tiny)equal(camera.*member(retail_seam::access::DeathOrientationW{}),.37f,"081E4370..81E439F first frame retains W");
    }
}
void freeFollowCases() { freeViewCases(false); }
void flybyCases() {
    Environment environment; Heights heights;
    CameraTemplate t; Receiver root(&t); Receiver camera(&t);
    root.radius = 1; // a nonzero forward displacement avoids a vertical look-at
    camera.parent(&root); camera.m_recordingValid = true;
    camera.m_frameTime = 0;
    heights.value = 2.00000000000001L;
    const Mat4& result = camera.getTransformationCVMFlyBy(0);
    // 081DD802 adds 0.5; 081DD808 compares live; 081DD815 stores.
    const float expected = flybyHeight(heights.value, 0);
    equal(result.m[13], expected, "081DD802..081DD815 fly-by clearance");
    check(heights.calls.size() == 1, "081DD7F7 post-view terrain query");
    root.radius = 0; heights.calls.clear();
    Receiver parallel(&t); parallel.parent(&root); parallel.m_recordingValid = true;
    parallel.m_frameTime = 0;
    // With radius zero the recorded/view position is zero. 081DD815
    // stores 2.5, then calcLookAtMatrix sees (0,2.5,0) -> (0,0,0).
    // The same -1 up-dot path above returns before translation, yielding 0.
    equal(parallel.getTransformationCVMFlyBy(0).m[13], 0,
          "083B73B3 parallel fly-by view returns before translation");
}
}
int main(int argc,char** argv) {
    return retail_seam::runFixtureBlocks(argc,argv,"terrain return fixture",{
#define BLOCK(name) {#name,name}
        BLOCK(spawnerCases),BLOCK(spawnerDisplacementCases),BLOCK(overheadCases),BLOCK(responseCases),BLOCK(freeInputCases),
        BLOCK(freeDeathCases),BLOCK(freeDeathStateCases),BLOCK(freeFollowCases),BLOCK(flybyCases)
#undef BLOCK
    },checks,failures);
}
#else
int main() {
    std::fputs("terrain return fixture requires the native POSIX replay environment\n", stderr);
    return 77;
}
#endif
