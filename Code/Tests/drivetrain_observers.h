// [TEMP] [CHOSEN, not recovered] Typed drivetrain boundary observers; unused calls abort.
#include "../BF2/Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../BF2/Physics/HeightmapCluster.h"
#include "../BF2/Physics/ICollisionMesh.h"
#include "../BF2/Math/LocalBoundingBox.h"
#include <cstdlib>
namespace dice { namespace hfe { namespace world {
struct SprintObserver : IPlayerControlObject {
    float sprintFactor=0.731917f;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned) const override { std::abort(); }
    IPlayer* getOccupingPlayer() const override { std::abort(); }
    bool isOccupied() const override { std::abort(); }
    bool enter(IPlayer* player) override { std::abort(); }
    void exit() override { std::abort(); }
    void exitPlayer() override { std::abort(); }
    void onEnter(IObject*) override { std::abort(); }
    void onExit() override { std::abort(); }
    int getPcoId() const override { std::abort(); }
    void setPcoId(int id) override { std::abort(); }
    std::map<int, ICameraObject*>* getCameras() override { std::abort(); }
    std::map<int, ICameraObject*>* getOwnCameras() override { std::abort(); }
    void nextCamera() override { std::abort(); }
    ICameraObject* getActiveCamera() override { std::abort(); }
    void setActiveCamera(int) override { std::abort(); }
    std::map<int, IPlayerControlObject*>* getPcos() override { std::abort(); }
    const std::vector<int>* getPcoPosId() override { std::abort(); }
    void addWeapon(IObject* weapon) override { std::abort(); }
    void* getWeapons() override { std::abort(); }
    IObject* getActiveWeapon(int) const override { std::abort(); }
    void* getWeapons(int) override { std::abort(); }
    void setActiveWeapon(IObject* weapon, int) override { std::abort(); }
    void toggleOnWeaponLock(IObject*) override { std::abort(); }
    int getArtPos() override { std::abort(); }
    void setTeam(int team) override { std::abort(); }
    void setDefaultTeam(int team) override { std::abort(); }
    int getTeam() override { std::abort(); }
    void setTimeToLiveUnused(float t) override { std::abort(); }
    void addPlayerInputObject(IObject*) override { std::abort(); }
    void removePlayerInputObject(IObject*) override { std::abort(); }
    void setObjectSpawnerId(int id) override { std::abort(); }
    int getObjectSpawnerId() const override { std::abort(); }
    void setObjectSpawnerHolding(bool holding) override { std::abort(); }
    bool getObjectSpawnerHolding() const override { std::abort(); }
    const Vec3& getNameTagOffset() override { std::abort(); }
    const Vec3& getRidingWithOffset() override { std::abort(); }
    float getRidingWithDistMod() override { std::abort(); }
    void addVehicleMod(VehicleMod mod) override { std::abort(); }
    void removeVehicleMod(VehicleMod mod) override { std::abort(); }
    int getVehicleMod(VehicleMod mod) override { std::abort(); }
    const std::string& getSoundFilter() const override { std::abort(); }
    float getShakeFactor() const override { std::abort(); }
    bool getIsSprinting() const override { return true; }
    float getSprintStamina() const override { std::abort(); }
    void setSprintStamina(float) override { std::abort(); }
    void setSprintStaminaDissipationFactor(float) override { std::abort(); }
    float getSprintFactor() override { return sprintFactor; }
    bool getIsUnderwater() const override { std::abort(); }
    float getNormalizedUnderwaterTime() const override { std::abort(); }
};
struct HeightObserver : IHeightmapCluster {
    float water=0, terrain=1;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned) const override { std::abort(); }
    void init() override { std::abort(); }
    void cleanup() override { std::abort(); }
    void reset() override { std::abort(); }
    void setClusterSize(int size) override { std::abort(); }
    int getClusterSize() const override { std::abort(); }
    void setHeightmapSize(int size) override { std::abort(); }
    int getHeightmapSize() const override { std::abort(); }
    int getWorldSize() const override { std::abort(); }
    void addHeightmap(const std::string& name, int sectorX, int sectorZ) override { std::abort(); }
    void setActiveHeightmap(IHeightmap* heightmap) override { std::abort(); }
    IHeightmap* getActiveHeightmap() const override { std::abort(); }
    IHeightmap* getPrimaryHeightmap() const override { std::abort(); }
    IHeightmap* getHeightmapInSector(int sectorX, int sectorZ) const override { std::abort(); }
    bool getSectorOfHeightmap(const IHeightmap* heightmap, int& sectorX, int& sectorZ) const override { std::abort(); }
    IHeightmap* getHeightmapInWorldCoords(float x, float z) const override { std::abort(); }
    void getSectorOfWorldCoords(float x, float z, int* sectorX, int* sectorZ) const override { std::abort(); }
    const Vec3& getPrimaryScale() const override { std::abort(); }
    const Vec3& getSecondaryScale() const override { std::abort(); }
    void setSeaWaterLevel(float level) override { std::abort(); }
    float getSeaWaterLevel() override { std::abort(); }
    int getHeightFromGrid(int x, int z) const override { std::abort(); }
    TerrainContactHeight getHeightInWorldCoords(float x, float z) const override { return terrain; }
    TerrainContactHeight getHeightInWorldCoords(const Vec3& p) const override { std::abort(); }
    TerrainContactHeight getWorldScaledHeightInWorldCoords(float x, float z) const override { std::abort(); }
    TerrainContactHeight getWorldScaledHeightInWorldCoords(const Vec3& p) const override { std::abort(); }
    void getNormalInWorldCoords(float x, float z, Vec3& normal) const override { std::abort(); }
    void getNormalInWorldCoords(const Vec3& p, Vec3& normal) const override { std::abort(); }
    TerrainContactHeight getHeightAndNormalInWorldCoords(float x, float z, Vec3& normal, unsigned char& material) const override { std::abort(); }
    bool getTriangleAndNormalAndMaterialInWorldCoords( float x, float z, Vec3& normal, Vec3& v0, Vec3& v1, Vec3& v2, unsigned char& material) const override { std::abort(); }
    bool getSquareInWorldCoords(float x, float z, Vec3* corners, bool& flipped) const override { std::abort(); }
    bool intersectRayInWorldCoords(const Vec3& from, const Vec3& to, Vec3& hitPoint, float& hitFraction, Vec3& hitNormal, unsigned char& material, bool twoSided) const override { std::abort(); }
    unsigned char getMaterialInWorldCoords(float x, float z) const override { std::abort(); }
    float getWaterLevelInWorldCoords(float x, float z) const override { return water; }
    float getWaterLevelInWorldCoords(const Vec3& p) const override { std::abort(); }
    bool isInsideHeightmapCluster(float x, float z) const override { std::abort(); }
    void intersectCameraRay() override { std::abort(); }
    void compileWaterMeshesIntoHeightmap() override { std::abort(); }
    void setUsePhongNormalInterpolation(bool on) override { std::abort(); }
    bool getUsePhongNormalInterpolation() const override { std::abort(); }
};
struct BoundsObserver : ICollisionMesh {
    LocalBoundingBox bounds;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned) const override { std::abort(); }
    void reset() override { std::abort(); }
    CollisionMeshTemplate* getTemplate() const override { std::abort(); }
    std::string getPathAndName() const override { std::abort(); }
    void createMaterialMapping(const IObjectTemplate* objectTemplate) override { std::abort(); }
    bool hasLod(int lod) override { return lod==1; }
    bool hasWreckGeom() const override { std::abort(); }
    bool setGeometry(bool wreckGeom) override { std::abort(); }
    void executeSetGeometry(bool) override { std::abort(); }
    bool getAdjacentCollisionFaceIndices(int geometry, int lod, unsigned int face, BaseVector3<unsigned short, VectorTraits3<unsigned short> >& out) const override { std::abort(); }
    unsigned int getVertexCount(int lod) override { std::abort(); }
    const void* getVertexVector(int lod) override { std::abort(); }
    int getMaterialForVertex(int lod, int vertex) override { std::abort(); }
    int getFaceCount(int lod) override { std::abort(); }
    const void* getFaceVector(int lod) override { std::abort(); }
    float getBoundingRadius(int lod) override { std::abort(); }
    const LocalBoundingBox* getBoundingBox(int lod) override { if (lod!=1) std::abort(); return &bounds; }
    bool getDistance(int lod, bool noFacingFilter, const Mat4& objectToWorld, const Mat4& worldToObject, const Vec3& rayStart, const Vec3& rayEnd, Vec3& outNormal, Vec3& outPosition, float& outPlaneDist, float& outAlong, int* outMaterial, CollisionFaceInfo* faceInfo, bool frontFaces, bool firstHit) const override { std::abort(); }
    bool getDistancePeek(int lod, bool noFacingFilter, const Mat4& objectToWorld, const Mat4& worldToObject, const Vec3& rayStart, const Vec3& rayEnd, Vec3& outNormal, Vec3& outPosition, float& outPlaneDist, float& outAlong, int* outMaterial, CollisionFaceInfo* faceInfo, bool frontFaces, bool firstHit) const override { std::abort(); }
    bool getDistanceToSphere(int lod, bool secondary, const Mat4& objectToWorld, const Mat4& worldToObject, const Vec3& center, const Vec3& velocity, float radius, std::vector<Vec3>& outNormals, std::vector<Vec3>& outPositions, std::vector<float>& outDistancesA, std::vector<float>& outDistancesB, std::vector<int>* outMaterials) const override { std::abort(); }
    bool getDistanceToCapsules(int lod, const Mat4& objectToWorld, const Mat4& worldToObject, const Vec3& p0, const Vec3& axis, float radius, std::vector<Vec3>& outNormals, std::vector<Vec3>& outPositions, std::vector<float>& outDistances) const override { std::abort(); }
    void drawDebugMesh(bool wreckGeom, int lod, const Mat4& transform, bool a, bool b, bool c) override { std::abort(); }
    int getEdgeIndexVectorSize(int lod) const override { std::abort(); }
    const void* getEdgeIndexVector(int lod) const override { std::abort(); }
    float getMaxBoundingRadius() const override { std::abort(); }
    bool getBoundingBoxMinMax(Vec3& outMin, Vec3& outMax) const override { std::abort(); }
    bool sameInstance(int, int, int, int) const override { std::abort(); }
};
} } }
