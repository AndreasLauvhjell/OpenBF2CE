// [TEMP] [CHOSEN, not recovered] The tree pass of the real ResponsePhysics::checkObjectVsObject
// against a real box: two real objects with real physics nodes and response components; only the
// collision meshes are fixtures (a box and a vertex count), and handleCollision records the normal
// it receives. No map or device. ELF 0x83668B0, BF2.exe 0x6E8B14, PE 0x69CCCF: the box-entry
// normal loses its y before it is normalised, so an entry through the top face yields zero.
// Production source: Physics/ResponsePhysics.cpp
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#define private public
#define protected public
#include "../BF2/Game/Objects/Object.h"
#include "../BF2/Game/Objects/ObjectLayoutAccess.h"
#include "../BF2/Game/Objects/Base/SimpleObjectTemplate.h"
#include "../BF2/Math/LocalBoundingBox.h"
#include "../BF2/Physics/ICollisionMesh.h"
#include "../BF2/Physics/PhysicsNode.h"
#include "../BF2/Physics/PhysicsNodeManager.h"
#include "../BF2/Physics/ResponsePhysics.h"
#include "../BF2/Physics/ResponsePhysicsManager.h"
#include "../BF2/Physics/StaticPhysicsNode.h"
#include "../BF2/Physics/StaticResponsePhysics.h"
#undef protected
#undef private
#include "../BF2/Core/EventManager.h"
#include "../BF2/Core/System.h"

namespace dice { namespace hfe { namespace world {
extern PhysicsNodeManager* physicsNodeManager;
extern ResponsePhysicsManager* responsePhysicsManager;
} } }

using namespace dice::hfe;
using namespace dice::hfe::world;

namespace {
int checks = 0, failures = 0;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)

bool near(float a, float b) { return std::fabs(a - b) < 1.0e-4f; }

// A one-LOD collision mesh: LOD 1 only, a bounding box, one vertex and material 0. Every slot the
// tree pass does not reach aborts.
struct BoxMesh : ICollisionMesh
{
    LocalBoundingBox box;
    float radius = 1.0f;

    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 1; }
    void* queryInterface(unsigned int) const override { return 0; }
    void reset() override { std::abort(); }
    CollisionMeshTemplate* getTemplate() const override { std::abort(); }
    std::string getPathAndName() const override { std::abort(); }
    void createMaterialMapping(const IObjectTemplate*) override { std::abort(); }
    bool hasLod(int lod) override { return lod == 1; }
    bool hasWreckGeom() const override { std::abort(); }
    bool setGeometry(bool) override { std::abort(); }
    void executeSetGeometry(bool) override { std::abort(); }
    bool getAdjacentCollisionFaceIndices(int, int, unsigned int,
        BaseVector3<unsigned short, VectorTraits3<unsigned short> >&) const override { std::abort(); }
    unsigned int getVertexCount(int) override { return 1; }
    const void* getVertexVector(int) override { std::abort(); }
    int getMaterialForVertex(int, int) override { return 0; }
    int getFaceCount(int) override { std::abort(); }
    const void* getFaceVector(int) override { std::abort(); }
    float getBoundingRadius(int) override { return radius; }
    const LocalBoundingBox* getBoundingBox(int) override { return &box; }
    bool getDistance(int, bool, const Mat4&, const Mat4&, const Vec3&, const Vec3&, Vec3&, Vec3&,
                     float&, float&, int*, CollisionFaceInfo*, bool, bool) const override { std::abort(); }
    bool getDistancePeek(int, bool, const Mat4&, const Mat4&, const Vec3&, const Vec3&, Vec3&, Vec3&,
                         float&, float&, int*, CollisionFaceInfo*, bool, bool) const override { std::abort(); }
    bool getDistanceToSphere(int, bool, const Mat4&, const Mat4&, const Vec3&, const Vec3&, float,
                             std::vector<Vec3>&, std::vector<Vec3>&, std::vector<float>&,
                             std::vector<float>&, std::vector<int>*) const override { std::abort(); }
    bool getDistanceToCapsules(int, const Mat4&, const Mat4&, const Vec3&, const Vec3&, float,
                               std::vector<Vec3>&, std::vector<Vec3>&,
                               std::vector<float>&) const override { std::abort(); }
    void drawDebugMesh(bool, int, const Mat4&, bool, bool, bool) override { std::abort(); }
    int getEdgeIndexVectorSize(int) const override { std::abort(); }
    const void* getEdgeIndexVector(int) const override { std::abort(); }
    float getMaxBoundingRadius() const override { return radius; }
    bool getBoundingBoxMinMax(Vec3&, Vec3&) const override { std::abort(); }
    bool sameInstance(int, int, int, int) const override { std::abort(); }
};

// Records the normal of the first collision it is told about and refuses it, so the pass
// continues without applying impulses.
struct RecordingObject : Object
{
    explicit RecordingObject(const IObjectTemplate* objectTemplate) : Object(objectTemplate) {}
    int collisions = 0;
    Vec3 normal = {0.0f, 0.0f, 0.0f};
    bool handleCollision(IObject*, const Vec3&, const Vec3& collisionNormal, const Vec3&, int, int,
                         CollisionFaceInfo*, CollisionFaceInfo*) override
    {
        if (collisions++ == 0)
            normal = collisionNormal;
        return false;
    }
};

Mat4 translation(float x, float y, float z)
{
    Mat4 m = Mat4::getIdentity();
    m.m[12] = x; m.m[13] = y; m.m[14] = z;
    return m;
}

struct Scene
{
    SimpleObjectTemplate* objectTemplate = new SimpleObjectTemplate();
    RecordingObject* vehicle = new RecordingObject(objectTemplate);
    RecordingObject* tree = new RecordingObject(objectTemplate);
    BoxMesh* vehicleMesh = new BoxMesh();
    BoxMesh* treeMesh = new BoxMesh();
    PhysicsNode* vehicleNode = new PhysicsNode();
    StaticPhysicsNode* treeNode = new StaticPhysicsNode();
    ResponsePhysics* vehicleResponse = new ResponsePhysics();
    StaticResponsePhysics* treeResponse = new StaticResponsePhysics();

    // The tree: a 2 x 4 x 2 box around the origin, rolled by treeRoll radians about z. The
    // vehicle: a 1 x 2 x 1 box at position, moving towards the tree, with a tree radius of 2; the
    // relative motion is velocity * dt.
    Scene(const Vec3& position, const Vec3& velocity, float treeRoll = 0.0f)
    {
        typedef object_detail::LayoutAccess L;
        treeMesh->box.m_min = Vec3{-1.0f, -2.0f, -1.0f};
        treeMesh->box.m_max = Vec3{1.0f, 2.0f, 1.0f};
        vehicleMesh->box.m_min = Vec3{-0.5f, -1.0f, -0.5f};
        vehicleMesh->box.m_max = Vec3{0.5f, 1.0f, 0.5f};
        L::flags(vehicle) |= 0x01000000u;          // roots, so getRootParent is the object itself
        L::flags(tree) |= 0x01000000u;
        // Written directly: setAbsoluteTransformation would refresh the object manager's grid.
        vehicle->m_absoluteTransformation = translation(position.x, position.y, position.z);
        Mat4 treeTransform = Mat4::getIdentity();
        treeTransform.m[0] = std::cos(treeRoll);  treeTransform.m[1] = std::sin(treeRoll);
        treeTransform.m[4] = -std::sin(treeRoll); treeTransform.m[5] = std::cos(treeRoll);
        tree->m_absoluteTransformation = treeTransform;
        L::flags(vehicle) |= 0x10000000u;          // the inverse transformations are recomputed
        L::flags(tree) |= 0x10000000u;
        L::collisionMesh(vehicle) = vehicleMesh;
        L::collisionMesh(tree) = treeMesh;
        vehicleNode->setObject(vehicle);
        treeNode->setObject(tree);
        L::physicsNode(vehicle) = vehicleNode;
        L::physicsNode(tree) = treeNode;
        vehicleResponse->setObject(vehicle);
        treeResponse->setObject(tree);
        L::responsePhysics(vehicle) = vehicleResponse;
        L::responsePhysics(tree) = treeResponse;
        vehicleNode->setTreeCollisionRadius(2.0f);
        vehicleNode->m_linearIntegrationVelocity = velocity;
        vehicleNode->m_positionalSpeed = Vec3{-1.0f, 0.0f, 0.0f};  // closing, above the speed gate
    }

    void run() { vehicleResponse->checkObjectVsObject(vehicle, tree, 1.0f, true); }
};
} // namespace

extern "C" int bf2ClientCheckMain(int, char**)
{
    g_system = new System();
    eventManager = new EventManager();
    physicsNodeManager = new PhysicsNodeManager();
    responsePhysicsManager = new ResponsePhysicsManager();

    {   // Entry through the +x side face: the outward normal (1, 0, 0), negated.
        Scene scene(Vec3{1.5f, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 0.0f});
        scene.run();
        CHECK(scene.vehicle->collisions == 1);
        CHECK(near(scene.vehicle->normal.x, -1.0f) && near(scene.vehicle->normal.y, 0.0f)
              && near(scene.vehicle->normal.z, 0.0f));
    }
    {   // Entry through the +x face of a tree rolled by 30 degrees: that face's normal
        // (0.866, 0.5, 0) is flattened to (1, 0, 0) before it is negated.
        Scene scene(Vec3{1.5f, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 0.0f}, 0.52359878f);
        scene.run();
        CHECK(scene.vehicle->collisions == 1);
        CHECK(near(scene.vehicle->normal.x, -1.0f) && near(scene.vehicle->normal.y, 0.0f)
              && near(scene.vehicle->normal.z, 0.0f));
    }
    {   // Entry through the top face: the vertical normal is flattened to the zero vector.
        Scene scene(Vec3{0.2f, 0.0f, 0.0f}, Vec3{0.0f, -2.5f, 0.0f});
        scene.run();
        CHECK(scene.vehicle->collisions == 1);
        CHECK(near(scene.vehicle->normal.x, 0.0f) && near(scene.vehicle->normal.y, 0.0f)
              && near(scene.vehicle->normal.z, 0.0f));
    }

    std::printf("tree collision: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
