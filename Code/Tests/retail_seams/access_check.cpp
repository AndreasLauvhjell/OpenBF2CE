// [TEMP] [CHOSEN, not recovered] Content-free seam linkage and ELF-derived checks.
// CMake selects this entry point only on UNIX; Windows builds the seam archives.
#if !defined(_WIN32)
#include "collision_culler.h"
#include "demo_camera.h"
#include "sound_quality.h"
#include "terrain_edges.h"
#include "player_id.h"
#include "unix_file_info.h"
#include "object_predicate.h"
#include "message_wrappers.h"
#include "null_nametag.h"
#include "helicopter_engine.h"
#include "projectile_attachment.h"
#include "projectile_update.h"
#include "laser_target.h"
#include "sticky_collision.h"
#include "physics_state.h"
#include "physics_node_fixture.h"
#include "movement_state.h"
#include "force_state.h"
#include "response_state.h"
#include "response_fixture.h"
#include "wing_state.h"
#include "spring_state.h"
#include "vehicle_state.h"
#include "traversal_state.h"
#include "../../BF2/Game/Objects/GrapplingHookRopeTemplate.h"
#include "../../BF2/Game/Objects/LandingGearTemplate.h"
#include "../../BF2/Game/Objects/RotationalBundleLeaves.h"
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "../../BF2/Physics/BasicPhysicsSystem.h"
#include "../../BF2/Physics/RotationalPointResponsePhysics.h"
#include "../../BF2/Physics/CollisionManager.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Physics/LatencyCompensation.h"
#include "../../BF2/Physics/HeightmapClusterEditable.h"
#include "../../BF2/Game/Utility/Vars.h"
#include "../../BF2/Physics/MaterialManager.h"
#include "../../BF2/Physics/Material.h"
#include "../../BF2/Physics/MMCell.h"
#include "../../BF2/Game/Objects/Game/CarEngine.h"
#include "../../BF2/IO/Stream/MemStream.h"
#include "detonation_math.h"
#include "object_flags.h"
#include "map_list.h"
#include "object_environment.h"
#include "python_fields.h"
#include "memory_allocator.h"
#include "memory_alloc_info.h"
#include "memory_trace.h"
#include "memory_pools.h"
#include "md5.h"
#include "combat_area.h"
#include "bone_animation.h"
#include "input_console.h"
#include "squad_console.h"
#include "effect_bundle_fixture.h"
#include "sampler_fixture.h"
#include "component_state.h"
#include "component_callbacks.h"
#include "../../BF2/Game/Objects/GenericFireArmTemplate.h"
#include "../../BF2/Game/Objects/ThrownFireCompTemplate.h"
#include "../../BF2/Game/Objects/Weapons/AmmoComponents/DefaultAmmoComp.h"
#include "../../BF2/Game/Objects/DefaultAmmoCompTemplate.h"
#include "../../BF2/Physics/IPhysicsNode.h"
#include "tracked_friction.h"
#include "ricochet_random.h"
#include "penetrate_random.h"
#include "deviation_table.h"
#include "normal_random.h"
#include "../../BF2/IO/Console/Console.h"
#include "../../BF2/Game/Objects/Weapons/DeviationComponents/SimpleDeviationComp.h"
#include "../../BF2/Game/Objects/Weapons/FireComponents/FireComp.h"
#include "../../BF2/Game/Objects/Projectiles/GenericProjectile.h"
#include "../../BF2/Game/Objects/Projectiles/GenericProjectileTemplate.h"
#include "../../BF2/Game/Objects/Projectiles/ProjectileCompTemplates.h"
#include "../../BF2/Game/Objects/Projectiles/DetonationComponents/DefaultDetonationComp.h"
#include "../../BF2/Game/Objects/Projectiles/FollowComponents/DefaultFollowComp.h"
#include "../../BF2/Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.h"
#include "../../BF2/Core/System.h"
#include "../../BF2/Core/EventManager.h"
#include "../../BF2/Animation/BoneAnimation/AnimationSystem.h"
#include "../../BF2/Animation/BoneAnimation/RagDoll.h"
#include "../../BF2/Animation/BoneAnimation/RagDollTemplate.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Core/ConsoleObject.h"

#include <cstdio>
#include <cstring>
#include <list>
#include <cfenv>
#include <limits>
#include "../../BF2/Platform/X87Compat.h"

namespace dice { namespace hfe { namespace world {
// [TEMP] Production list accessors already declared in ModuleRegistry.cpp.
std::list<ConsoleObject*>& objTemplBaseConsoleObjects();
std::list<ConsoleObject*>& objTemplVehicleConsoleObjects();
} } }

namespace dice { namespace hfe { namespace memory {
// The engine's CRT instrumentation hooks, independently defined in BF2Log/BF2Engine.
void nextVisualFrame();
void register_err_callback(void (*)(bool, const char*));
} } }

namespace {
// [TEMP] Observe the legacy recording state without changing its production ABI.
template<class Tag, typename Tag::Type Member> struct MemberAccess
{ friend typename Tag::Type member(Tag) { return Member; } };
struct LegacyLevel
{
    using Type = dice::hfe::io::OldConsole::Level* dice::hfe::io::OldConsole::*;
    friend Type member(LegacyLevel);
};
template struct MemberAccess<LegacyLevel, &dice::hfe::io::OldConsole::m_currentLevel>;
int failures;
void check(bool condition, const char* message)
{
    if (!condition) { ++failures; std::fprintf(stderr, "FAIL %s\n", message); }
}
unsigned int bits(float value)
{
    unsigned int result;
    std::memcpy(&result, &value, sizeof(result));
    return result;
}
struct DetonationProbe : dice::hfe::world::DefaultDetonationComp
{
    explicit DetonationProbe(dice::hfe::world::DefaultDetonationCompTemplate* t)
        : DefaultDetonationComp(t) {}
    unsigned int calls=0;
    int material=-1;
    dice::hfe::Vec3 at{0,0,0};
    void detonate(dice::hfe::world::IObject*,int m,dice::hfe::Vec3 p,unsigned int,
                  dice::hfe::Vec3,dice::hfe::world::CollisionFaceInfo*) override
    { ++calls; material=m; at=p; }
};
struct PositionQueries {
    dice::hfe::Vec3 owner{0,0,0};
    unsigned int positions=0,materials=0;
};
struct MovingTarget : dice::hfe::world::GenericProjectile
{
    PositionQueries& queries;
    dice::hfe::Vec3 position{0,0,0};
    MovingTarget(dice::hfe::world::GenericProjectileTemplate* t,PositionQueries& q)
        : GenericProjectile(t),queries(q) { updateFlags(0x01000000u,0); }
    ~MovingTarget() { Object::destroy(false); }
    const dice::hfe::Vec3& getAbsolutePosition() const override
    { queries.owner.x=10.0f; return position; }
};
struct LaserProbe : dice::hfe::world::LPTargetComp
{
    explicit LaserProbe(dice::hfe::world::LPTargetCompTemplate* t) : LPTargetComp(t) {}
    unsigned calls=0;
    void setTargetObject(dice::hfe::world::IObject* object, bool locked,
                         dice::hfe::world::IObject* vehicle) override
    { check(!object && !locked && !vehicle,"laser null-target callback arguments"); ++calls; }
};
struct MotionProbe : dice::hfe::world::PhysicsNode
{
    dice::hfe::Vec3 position{10,20,30};
    unsigned adds=0, positions=0;
    const dice::hfe::Vec3& getAbsolutePosition() const override { return position; }
    void setAbsolutePosition(const dice::hfe::Vec3& value) override { position=value; ++positions; }
    // Models only the two virtual additions observed at 0x0835FCBA/0x0835FD41.
    void addPositionalSpeed(const dice::hfe::Vec3& value) override
    { m_positionalSpeed.x+=value.x; m_positionalSpeed.y+=value.y; m_positionalSpeed.z+=value.z; ++adds; }
};
struct TrailProbe : dice::hfe::world::Object
{
    explicit TrailProbe(const dice::hfe::world::IObjectTemplate* t) : Object(t) {}
    ~TrailProbe() { Object::destroy(false); }
    dice::hfe::Mat4 transform=dice::hfe::Mat4::getIdentity();
    unsigned phase=0;
    void setAbsoluteTransformation(const dice::hfe::Mat4& value) override
    { check(phase==0,"trail transform first"); transform=value; phase=1; }
    void init() override { check(phase==1,"trail initializes after transform"); phase=2; }
    void handleMessage(dice::hfe::world::TemplateMessage message,dice::hfe::world::IPlayer* player,bool flag) override
    { check(phase==2 && static_cast<int>(message)==0 && !player && !flag,"trail start message arguments"); phase=3; }
};
struct PhysicsTickProbe : MotionProbe
{
    dice::hfe::world::IPhysicsNode* getRootNode() override { return this; }
    bool getIsSleeping() const override { return false; }
    bool getShouldGravityCompensateOnContact() const override { return false; }
};
struct PointObjectProbe : dice::hfe::world::Object
{
    explicit PointObjectProbe(const dice::hfe::world::IObjectTemplate* t) : Object(t) {}
    ~PointObjectProbe() { Object::destroy(false); }
    dice::hfe::Vec3 position{-1,-1,-1};
    const dice::hfe::Vec3& getAbsolutePosition() const override { return position; }
    void setAbsolutePosition(const dice::hfe::Vec3& value) override { position=value; }
};
struct AngularProbe : dice::hfe::world::PhysicsNode
{
    dice::hfe::Vec3 inverse{1,1,1};
    dice::hfe::Mat4 matrix{};
    unsigned adds=0;
    const dice::hfe::Vec3& getInverseInertia() override { return inverse; }
    const dice::hfe::Mat4& getAbsoluteTransformation() const override { return matrix; }
    void setAbsoluteTransformation(const dice::hfe::Mat4& value) override { matrix=value; }
    void addRotationalSpeed(const dice::hfe::Vec3& value) override
    { m_rotationalSpeed.x+=value.x; m_rotationalSpeed.y+=value.y; m_rotationalSpeed.z+=value.z; ++adds; }
};
struct GravityProbe : dice::hfe::world::BasicPhysicsSystem
{
    dice::hfe::world::PointPhysicsNode* point=nullptr;
    float getGravity() override
    {
        point->setGravityModifier(2);
        point->setPositionalAcceleration({0,0.5f,0});
        return 3;
    }
};
unsigned rotationCalls;
float rotationDegrees;
dice::hfe::Vec3 rotationAxis;
void observeRotation(float degrees, const dice::hfe::Vec3& axis)
{ ++rotationCalls; rotationDegrees=degrees; rotationAxis=axis; }
}

int main()
{
    retail_seam::PhysicsNodeFixture physicsEnvironment;
    using namespace retail_seam;
    using namespace dice::hfe;
    // Keep the real node manager and object services alive for every stack probe.
    // Nested sampler fixtures restore these services before the probes tear down.
    RandomDistribution environmentDistribution{};
    ProjectileLifetimeFixture environment(0,environmentDistribution);
    EventManager events;
    EventManager* const initialEvents=eventManager;
    eventManager=&events;
    {
        // ELF 083851A0/083852F0/08386990/08386BD0: real cluster queries with borrowed tiles.
        struct ClusterProbe : world::HeightmapCluster {
            explicit ClusterProbe(world::IHeightmap* tile) {
                m_clusterSize=3; m_heightmapSize=0x1.000006p0f;
                m_heightmaps=new world::IHeightmap*[9];
                for (int i=0;i<9;++i) m_heightmaps[i]=tile;
            }
            ~ClusterProbe() { for (int i=0;i<9;++i) m_heightmaps[i]=nullptr; }
        };
        world::Heightmap tile;
        ClusterProbe cluster(&tile);
        check(cluster.getHeightmapInWorldCoords(0x1.800008p0f,0)==&tile,
            "083851E2 cluster bound retains half-ulp excess");
        check(!cluster.isInsideHeightmapCluster(std::numeric_limits<float>::quiet_NaN(),0),
            "083869D5 unordered cluster coordinate refused");
        int sx=99,sz=99;
        cluster.getSectorOfWorldCoords(4,-4,&sx,&sz);
        check(sx==4 && sz==-4,"083852F0 repeated sector traversal");
        Vec3 clipped{3,1,0};
        cluster.clipRay({0,-1,0},clipped,1,0);
        check(clipped.x==1 && clipped.y==-0x1.555556p-2f && clipped.z==0,
            "08386C3C..08386C6A live one-third clip quotient");
    }
    {
        // ELF 08388975..083889E3: dispatch both height getters and setter float arguments.
        struct HeightForwardProbe : world::HeightmapClusterEditable {
            float saved=0; int flags=-1; unsigned calls=0;
            world::TerrainContactHeight value() const {
#if DEDICATED && !defined(_MSC_VER)
                return bf2x87::add(bf2x87::wide(1),bf2x87::wide(0x1p-24f));
#else
                return 1;
#endif
            }
            world::TerrainContactHeight getHeightInWorldCoords(float,float) const override { return value(); }
            world::TerrainContactHeight getWorldScaledHeightInWorldCoords(float,float) const override { return value(); }
            void setHeightInWorldCoords(float x,float z,float y) override {
                check(x==2 && z==3,"0838898C height setter coordinates"); saved=y; ++calls;
            }
            void setWorldScaledHeightInWorldCoords(float x,float z,float y,int f) override {
                check(x==2 && z==3,"083889E3 scaled height setter coordinates"); saved=y; flags=f; ++calls;
            }
        } cluster;
        cluster.addHeightInWorldCoords(2,3,-1);
        check(cluster.saved==0x1p-24f && cluster.calls==1,"08388982 live height addition");
        cluster.addWorldScaledHeightInWorldCoords(2,3,-1,7);
        check(cluster.saved==0x1p-24f && cluster.calls==2 && cluster.flags==7,
            "083889D1 scaled height addition and flags");
    }
    {
        // ELF 083610E0..083612B8: owned history arrays and real quaternion/matrix consumers.
        struct LatencyTransformProbe : world::PhysicsNode {
            LatencyTransformProbe() {
                m_latencyPositions=new Vec3[16]{}; m_latencyRotations=new Quat[16]{};
                for (int i=0;i<16;++i) m_latencyRotations[i].w=1;
                m_latencyPositions[0]={-1,5,3}; m_latencyPositions[1]={3,9,7}; m_latencyIndex=2;
            }
        } node;
        const Mat4& interpolated=node.getLatencyCompensatedTransformation(.05f,nullptr);
        check(interpolated.m[12]==1 && interpolated.m[13]==7 && interpolated.m[14]==5 &&
            interpolated.m[0]==1 && interpolated.m[5]==1 && interpolated.m[10]==1,
            "0836122A latency ring interpolation and quaternion dispatch");
    }
    {
        // ELF 08389150..083895D6: zero-sized cluster visits sector (0,0),
        // normalized centre maps to sample (1,1); stored height quotient truncates.
        struct EditableCluster : world::HeightmapClusterEditable {
            world::IHeightmap* tile;
            explicit EditableCluster(world::IHeightmap* value) : tile(value) {}
            world::IHeightmap* getHeightmapInSector(int x,int z) const override
            { check(x==0 && z==0,"editable cluster sector arguments"); return tile; }
        };
        for (int resolution : {8,16}) {
            world::HeightmapEditable tile;
            tile.setBitResolution(resolution); tile.setSize(3,3);
            tile.setScale({1,2,1}); tile.setPos(0,0); tile.createHeightData(0);
            EditableCluster cluster(&tile);
            cluster._setHeight(0,0,300);
            check(tile.getHeightFromGrid(0,0)==150 && tile.getHeightFromGrid(-1,-1)==0,
                "editable cluster centre height sample and scale");
            cluster._setHeight(std::numeric_limits<float>::quiet_NaN(),0,12);
            check(tile.getHeightFromGrid(0,0)==150,"editable cluster unordered coordinate refusal");
            delete[] terrainEditBuffer(tile);
        }
    }
    {
        struct BrushProbe : world::HeightmapClusterEditable {
            world::Heightmap* tile; unsigned adds=0,sets=0; float last=0; int lastFlags=0;
            mutable unsigned setup=0;
            explicit BrushProbe(world::Heightmap* value):tile(value) { m_primaryHeightmap=tile; }
            ~BrushProbe() { m_primaryHeightmap=nullptr; }
            int getClusterSize() const override { check(setup==0,"08389630 brush count precedes size"); setup=1; return 1; }
            int getHeightmapSize() const override { check(setup==1,"0838963A brush size follows count"); setup=2; return 2; }
            world::IHeightmap* getHeightmapInWorldCoords(float,float) const override { return tile; }
            world::TerrainContactHeight getWorldScaledHeightInWorldCoords(float,float) const override { return 5; }
            void addWorldScaledHeightInWorldCoords(float,float,float amount,int flags) override
            { last=amount;lastFlags=flags;++adds; }
            void setWorldScaledHeightInWorldCoords(float,float,float value,int flags) override
            { last=value;lastFlags=flags;++sets; }
        };
        world::Heightmap tile; tile.setScale({1,1,1});
        BrushProbe brush(&tile);
        brush.modifyHeight(0,0,1,2,7);
        check(brush.adds==3 && brush.last==2 && brush.lastFlags==7,"08389802 brush centre has unit cosine weight");
        brush.setup=0; brush.setHeight(0,0,1,2,10,9);
        check(brush.sets==3 && brush.last==7 && brush.lastFlags==9,"08389BC4 brush moves centre toward target");
        brush.setup=0; brush.smooth(0,0,1,2,11);
        check(brush.adds==7 && brush.last==0 && brush.lastFlags==11,"0838A116 constant neighbourhood and buffered outside zero");
        brush.setup=0; brush.random(0,0,1,2,13);
        check(brush.adds==10 && brush.last>=-2 && brush.last<=2 && brush.lastFlags==13,"0838A4D5 random affine range and three accepted samples");
    }
    {
        struct EdgeTile : world::Heightmap {
            mutable unsigned heights=0;
            world::TerrainContactHeight getHeightInWorldCoords(float,float) const override {++heights;return 5;}
        } tile;
        tile.setSize(1,1); tile.setScale({1,1,1});
        struct EdgeProbe : world::HeightmapClusterEditable {
            EdgeTile* tile; mutable unsigned pairs=0;
            explicit EdgeProbe(EdgeTile* value):tile(value) {}
            world::IHeightmap* getHeightmapInSector(int,int) const override {return tile;}
            world::TerrainContactHeight getHeightInWorldCoords(float x,float z) const override {
                if (pairs%2) check(!std::signbit(x) && !std::signbit(z),"0838A791..0838A79F equal edge clamp chooses positive-zero bound");
                ++pairs;return 5;
            }
        } cluster(&tile);
        const int mode=std::fegetround(); std::fesetround(FE_TONEAREST);
        cluster.smoothEdges(0,0,1);
        check(cluster.pairs==8,"0838A720..0838ACD1 four zero-length edge pairs");
        cluster.stitchEdges();
        check(tile.heights==8,"0838B100..0838B693 four perimeter and four coarse previous-height queries");
        std::fesetround(mode);
    }
    {
        struct CameraRayProbe : world::HeightmapCluster {
            mutable unsigned rays=0;
            bool intersectRayInWorldCoords(const Vec3& from,const Vec3& to,Vec3&,float&,Vec3&,unsigned char&,bool twoSided) const override {
                if (rays==0) check(from.x==749.239f && from.y==61 && from.z==-491.325f &&
                    to.x==747.994f && to.y==61 && to.z==-492.89f,"0838620C fixed first camera ray");
                if (rays==33) check(from.x==13 && from.y==1 && from.z==9 && to.x==11 && to.y==45 && to.z==10,
                    "083866CB fixed final camera ray");
                check(twoSided,"08386760 camera rays are two-sided"); ++rays; return false;
            }
        } cluster;
        int* freeze=Vars::getInt("hc_freeze",0); const int oldFreeze=*freeze;
        *freeze=1; cluster.intersectCameraRay(); *freeze=oldFreeze;
        check(cluster.rays==34,"083866DD camera query count");
    }
    {
        struct RayTile : world::Heightmap {
            mutable unsigned rays=0;
            world::TerrainContactHeight getLowBoundaryX() const override { return -2; }
            world::TerrainContactHeight getHighBoundaryX() const override { return 0; }
            world::TerrainContactHeight getLowBoundaryZ() const override { return -2; }
            world::TerrainContactHeight getHighBoundaryZ() const override { return 2; }
            bool intersectRayInWorldCoords(const Vec3& from,const Vec3& to,Vec3&,float&,Vec3&,unsigned char&,bool) override {
                check(from.x==(rays?0:-1) && to.x==(rays?1:0) && from.y==1 && to.y==1,
                    "08385C7D..08385D41 split tile segment endpoints"); ++rays; return false;
            }
        } tile;
        tile.setScale({1,1,1});
        struct RayCluster : world::HeightmapCluster {
            RayTile* tile;
            explicit RayCluster(RayTile* value):tile(value) {m_primaryHeightmap=tile;m_heightmapSize=8;m_clusterSize=3;}
            ~RayCluster() {m_primaryHeightmap=nullptr;m_clusterSize=0;}
            world::IHeightmap* getHeightmapInWorldCoords(float,float) const override {return tile;}
            world::IHeightmap* getHeightmapInSector(int,int) const override {return tile;}
            void getSectorOfWorldCoords(float x,float,int* sx,int* sz) const override {*sx=x<0?0:1;*sz=0;}
            world::TerrainContactHeight getHeightAndNormalInWorldCoords(float,float,Vec3& normal,unsigned char& material) const override
            {normal={1,0,0};material=7;return 1;}
            float getWaterLevelInWorldCoords(float,float) const override {return 2;}
        } cluster(&tile);
        Vec3 point{},normal{}; float fraction=0; unsigned char material=0;
        check(cluster.intersectRayInWorldCoords({0,3,0},{0,0,0},point,fraction,normal,material,true) &&
            point.y==2 && fraction==-2 && normal.y==1 && material==1,"08385F3C vertical water shortcut");
        check(cluster.intersectRayInWorldCoords({0,3,0},{0,0,0},point,fraction,normal,material,false) &&
            point.y==1 && fraction==-1 && normal.x==1 && material==7,"08386027 vertical terrain shortcut");
        check(!cluster.intersectRayInWorldCoords({-1,1,0},{1,1,0},point,fraction,normal,material,true) && tile.rays==2,
            "08385B30 cluster traverses both tile segments");
    }
    {
        float* debug=Vars::getFloat("phy-latencyComp-debug",-1);
        float* maximum=Vars::getFloat("phy-latencyComp-max",.3f);
        const float previousDebug=*debug,previousMaximum=*maximum;
        const bool enabled=world::LatencyCompensation::m_isEnabled;
        float* defaultLatency=Vars::getFloat("phy-latencyComp-default",.05f);
        const float savedDefault=*defaultLatency;
        // ELF 0835C694..0835C6A6 keeps the sum live and retains unordered input.
        world::LatencyCompensation::m_isEnabled=true; *defaultLatency=.1f; *maximum=2;
#if DEDICATED && !defined(_MSC_VER)
        check(world::LatencyCompensation::convertLatency(1)==bf2x87::add(bf2x87::wide(1),bf2x87::wide(.1f)),
            "0835C694 live converted latency");
#endif
        check(std::isnan(static_cast<float>(world::LatencyCompensation::convertLatency(std::numeric_limits<float>::quiet_NaN()))),
            "0835C6A1 unordered converted latency");
        *defaultLatency=savedDefault;
        world::LatencyCompensation::m_isEnabled=false; *debug=.2f; *maximum=.3f;
        check(world::LatencyCompensation::convertLatency(1)==0,"0835C6A9 disabled converted latency");
        // ELF 0835C5B0..0835C673: debug precedes enabled/null gates and the upper clamp.
        check(world::LatencyCompensation::getLatency(nullptr)==.2f,"latency debug overrides disabled/null");
        *debug=-1;
        check(world::LatencyCompensation::getLatency(nullptr)==0,"latency disabled/null refusal");
        *debug=std::numeric_limits<float>::quiet_NaN();
        check(std::isnan(world::LatencyCompensation::getLatency(nullptr)),"latency unordered debug bypasses refusal");
        *debug=previousDebug; *maximum=previousMaximum; world::LatencyCompensation::m_isEnabled=enabled;
    }
    {
        dice::anim::RagDollTemplate pose;
        pose.m_particleIndexes[31]=0; pose.m_particleIndexes[1]=1; pose.m_particleIndexes[6]=2;
        dice::anim::RagDoll body(pose);
        body.m_particles.emplace_back(Vec3{0,0,0},31,1,.1f);
        body.m_particles.emplace_back(Vec3{-1,0,0},1,1,.1f);
        body.m_particles.emplace_back(Vec3{0,1,0},6,1,.1f);
        // ELF 08345E70: (H6-S) cross (S-H1), normalized, points along negative Z.
        const Vec3 forward=body.getForward();
        check(forward.x==0 && forward.y==0 && forward.z==-1,"ragdoll forward cross-product order");
#if DEDICATED && !defined(_MSC_VER)
        // ELF 08345FAD..08345FD4: store length-1 before clearing its sign.
        // These positions give the live cross (1,a,b); upward rounding enters
        // normalization, whose component stores round back to these values.
        const int rounding=std::fegetround();
        std::fesetround(FE_UPWARD);
        const float a=0x1.ffffe2p-13f,b=0x1.00000ep-12f;
        body.m_particles[0].m_position={0,0,1};
        body.m_particles[1].m_position={b,0,0};
        body.m_particles[2].m_position={-a,1,1};
        const Vec3 nearUnit=body.getForward();
        check(nearUnit.x==1 && nearUnit.y==a && nearUnit.z==b,
            "ragdoll forward signed near-unit store under upward rounding");
        // The opposite rounding direction also changes the returned components.
        std::fesetround(FE_DOWNWARD);
        const float downA=0x1.fffe02p-13f,downB=0x1.0000fep-12f;
        body.m_particles[0].m_position={0,0,0};
        body.m_particles[1].m_position={-downA,-1,0};
        body.m_particles[2].m_position={downB,0,1};
        const Vec3 normalized=body.getForward();
        check(normalized.x==-1 && normalized.y==downA && normalized.z==downB,
            "ragdoll forward returned components under downward rounding");
        std::fesetround(rounding);
        body.m_particles[0].m_position={0,0,0};
        body.m_particles[1].m_position={-1,0,0};
        body.m_particles[2].m_position={0,1,0};
#endif
        // ELF 08341B30: a nonnegative bone receives the supplied force once.
        body.addForce(31,{2,3,4}); body.addForce(31,{8,9,10});
        check(body.m_particles[0].m_force.x==2 && body.m_particles[0].m_force.y==3 &&
            body.m_particles[0].m_force.z==4 && body.m_forceApplied,"ragdoll force one-shot latch");
    }
    {
        struct RopeReplay : world::GrapplingHookRope {
            explicit RopeReplay(const world::GrapplingHookRopeTemplate* t) : GrapplingHookRope(t) {}
            ~RopeReplay() { Object::destroy(false); }
        };
        world::GrapplingHookRopeTemplate definition;
        RopeReplay rope(&definition);
        RopeSimulationState state{};
        state.particles.resize(2); state.force={1,2,3}; state.awake=true;
        state.particles[0].m_position={2,3,4}; state.particles[0].m_previousPosition={1,1,1};
        state.particles[0].m_force={2,3,4}; state.particles[1].m_eventFlag=true;
        state.particles[1].m_position={8,9,10}; state.particles[1].m_force={4,5,6};
        state.particles[1].m_previousPosition={5,6,7};
        setRopeSimulationState(rope,state); ropeDoPhysics(rope);
        const auto next=ropeSimulationState(rope);
        // ELF 0817874A..08178759: pinned particles restore their previous position.
        // ELF 08178765..0817876F: both paths clear force; unhooked damping is one.
        check(next.particles[0].m_position.x==6 && next.particles[0].m_position.y==10 &&
            next.particles[0].m_position.z==14 && next.particles[0].m_previousPosition.x==2 &&
            next.particles[0].m_force.x==0 && next.particles[1].m_position.x==5 &&
            next.particles[1].m_position.y==6 && next.particles[1].m_position.z==7 &&
            next.particles[1].m_previousPosition.x==5 && next.particles[1].m_force.x==0,
            "rope real fixed-step particle and pinned paths");
    }
    {
        struct LadderReplay : world::Ladder {
            explicit LadderReplay(const world::LadderTemplate* t) : Ladder(t),matrix(Mat4::getIdentity()) {}
            ~LadderReplay() { Object::destroy(false); }
            Mat4 matrix;
            Vec3 position{2,3,4};
            const Vec3& getAbsolutePosition() const override { return position; }
            const Mat4& getAbsoluteTransformation() const override { return matrix; }
        };
        world::LadderTemplate definition;
        LadderReplay ladder(&definition); setLadderBounds(ladder,10,13,3);
        const Vec3 exit=world::LadderContainer::_getExitPosition(&ladder,{5,6,7},world::LadderExitNone);
        // ELF 0818C240..0818C4D4: even the no-exit case receives the unconditional Y bias.
        check(exit.x==5 && exit.y==6+1.01f && exit.z==7,"ladder container no-exit Y bias");
    }
    {
        EngineFeedbackFixture fixture;
        fixture.objectTemplate.setEngineType(4);
        const float cases[][3]={{0.5f,0.7f,0.7f},{0.5f,0.1f,0.3f},
            {-0.5f,0.7f,0.3f},{-0.5f,0.1f,0.1f}};
        for (const auto& c:cases) {
            setResponseEngineState(fixture.engine,{1,c[0],0,{},false,0,0});
            auto state=engineControlState(fixture.engine);
            state.load=0.3f; setEngineControlState(fixture.engine,state);
            fixture.engine.feedbackLoop({c[1],0,0},{1,0,0});
            // ELF 082A15CD..082A15E5 / 082A1644..082A1650.
            check(engineControlState(fixture.engine).load==c[2],"engine feedback minimum/maximum selection");
        }
    }
    {
        PointResponseFixture fixture;
        ResponseHeightmapFixture terrain;
        dice::hfe::world::ResponsePhysics terrainResponse;
        terrainResponse.setObject(&fixture.own);
        IBase* const previousTerrain=dice::hfe::world::heightmapCluster;
        dice::hfe::world::heightmapCluster=&terrain;
        terrain.height=3;
        fixture.own.position={2,-1,4};
        terrainResponse.checkVsTerrain(0);
        dice::hfe::world::heightmapCluster=previousTerrain;
        // ELF 08369E50: height query and lift precede the zero-vertex return.
        check(fixture.own.position.y==3 && terrain.queries.size()==1 &&
            terrain.queries[0].kind==0 && terrain.queries[0].x==2 && terrain.queries[0].z==4,
            "terrain response heightmap replay lift and zero-vertex exit");
        fixture.own.position={0,0,0};
        setPhysicsFixToParent(fixture.ownNode,false);
        fixture.mesh.box.m_derivedDataDirty=false;
        fixture.mesh.box.m_size={2,4,6};
        setInverseInertiaCache(fixture.ownNode,false,{0,0,0});
        const Vec3 inertia=fixture.ownNode.getInverseInertia();
        // ELF 08360CDF..08360D2F: 3/(y*y+z*z), 3/(z*z+x*x), 3/(x*x+y*y).
        check(inertia.x==3.0f/52.0f && inertia.y==3.0f/40.0f && inertia.z==3.0f/20.0f &&
              inverseInertiaCacheValid(fixture.ownNode) && fixture.mesh.queries==1,
              "inverse inertia real LOD-1 object graph and cache latch");
        fixture.other.position={1,1,1}; fixture.otherNode.mass=2; fixture.otherNode.sleeping=true;
        auto state=pointContactState(fixture.response);
        state.depth=4; state.other=&fixture.other; state.point={3,4,5}; state.position={1,2,3};
        state.speed={0,-1,0}; state.normal={0,1,0}; state.underwater=0.25f;
        setPointContactState(fixture.response,state);
        const auto old=exchangePointResponseTuning({0.01f,10,0});
        fixture.response.solveImpulse(&fixture.ownNode);
        exchangePointResponseTuning(old);
        // ELF 08363A42..08363DCC: collision, water, depth reset, wake and impulse callback.
        check(fixture.own.collisions==1 && fixture.own.collisionOther==&fixture.other &&
              fixture.own.penetration.x==2 && fixture.ownNode.water==0.25f &&
              pointContactState(fixture.response).depth==-1 && fixture.otherNode.wakes==1 &&
              fixture.impulse.calls==1 && fixture.impulse.position.x==2 && fixture.impulse.position.y==3 &&
              fixture.impulse.acceleration.y==5 && fixture.impulse.direction.y==-1 &&
              fixture.impulse.depth==0 && fixture.impulse.ownMaterial==0 && fixture.impulse.otherMaterial==0,
              "point response complete typed collision and impulse graph");
        for (unsigned cid:{world::CID_SpringTemplate,world::CID_SoldierTemplate}) {
            fixture.otherTemplate.classId=cid;
            fixture.otherNode.wakes=fixture.impulse.calls=0;
            setPointContactState(fixture.response,state);
            fixture.response.solveImpulse(&fixture.ownNode);
            // ELF 08363B01..08363B31: class refusals follow contact-depth reset.
            check(pointContactState(fixture.response).depth==-1 && !fixture.otherNode.wakes &&
                  !fixture.impulse.calls,"point response template-class early return");
        }
        fixture.otherTemplate.classId=0;
        setPhysicsMotion(fixture.ownNode,{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},true,false});
        physicsUnderWater(fixture.ownNode)=0.25f;
        // ELF 0835FF66 reads the real object's template class in the underwater arm.
        // With zero speed/acceleration and dt zero, 0835FE5B..0835FF45 retains the origin.
        fixture.ownNode.updatePositionalPhysics(0);
        check(fixture.own.position.x==0 && fixture.own.position.y==0 && fixture.own.position.z==0,
              "underwater integration has a real object and template");
        Vec3 rotation{181,-181,360};
        // ELF 082AC91C/082AC930: exactly one 360-degree correction on the chosen lane.
        world::clipRotation(rotation,0); world::clipRotation(rotation,1); world::clipRotation(rotation,2);
        check(rotation.x==-179 && rotation.y==179 && rotation.z==0,"rotor single-turn component wrap");
    }
    {
        world::SimpleObjectTemplate simple;
        world::ParticleTemplate particle;
        templateFloater(simple)=0.25f;
        templateFloater(particle)=0.5f;
        check(simple.getClassID()==0x947e && particle.getClassID()==0x947b &&
              templateFloater(simple)==0.25f && templateFloater(particle)==0.5f,
              "underwater template class and floater replay access");
        PhysicsBoxFixture mesh;
        mesh.box.m_min={-1,-2,-3}; mesh.box.m_max={4,5,6};
        check(mesh.getBoundingBox(1)->m_max.z==6 && mesh.queries==1,
              "LOD-1 drag-area box replay answer");
        PhysicsEnvironmentFixture system;
        system.gravity=-3; system.wind={1,2,3};
        check(system.getGravity()==-3 && system.getWind().y==2 &&
              system.gravityQueries==1 && system.windQueries==1,
              "gravity and wind replay answers");
        PointObjectProbe object(&simple);
        world::PhysicsNode node;
        setPhysicsObjectLinks(object,&mesh,&node);
        setPhysicsObjectLinks(object,nullptr,nullptr);
        AngularProbe angular;
        angular.setObject(&object);
        angular.matrix=Mat4::getIdentity();
        setPhysicsMotion(angular,{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},true,false});
        setPhysicsAngularMotion(angular,{{0,0,1},{0,0,0},{0,0,0},{0,0,0},{1,1,1},0});
        physicsUnderWater(angular)=1;
        const auto tuning=exchangeAngularTuning({1,0.5f,1});
        const auto observer=exchangeRotationObserver(observeRotation);
        rotationCalls=0;
        angular.updateRotationalPhysics(0.5f);
        exchangeRotationObserver(observer);
        exchangeAngularTuning(tuning);
        // ELF 083609CC..08360A42 selects water damping; 08360678..083606E2
        // gives speed .5 and integration .75; 083607EC..0836086C passes .375*57.295776.
        check(physicsAngularMotion(angular).speed.z==0.5f && rotationCalls==1 &&
              bits(rotationDegrees)==0x41abe328u && rotationAxis.x==0 &&
              rotationAxis.y==0 && rotationAxis.z==1,"water damping and rotation argument observer");
    }
    {
        world::PointResponsePhysics response;
        auto contact=pointContactState(response);
        contact.depth=4; contact.point={1,2,3}; contact.speed={4,5,6}; contact.underwater=0.25f;
        setPointContactState(response,contact);
        check(pointContactState(response).point.z==3 && pointContactState(response).underwater==0.25f,
              "point response raw contact replay access");
        const auto tuning=exchangePointResponseTuning({0.125f,5,100});
        const auto changed=exchangePointResponseTuning(tuning);
        check(changed.wakeSpeed==0.125f && changed.nudge==5 && changed.debugDistance==100,
              "point response replay tuning exchange");
        world::ResponsePhysics mesh;
        auto state=responseContactState(mesh);
        state.count=3; state.positionAdjust={1,2,3};
        world::ResponsePhysics::Contact record{}; record.normalSpeed=4;
        state.contacts.push_back(record);
        setResponseContactState(mesh,state);
        check(responseContactState(mesh).contacts[0].normalSpeed==4 && responseContactState(mesh).count==3,
              "mesh response raw contact-vector replay access");
        auto solve=responseSolveState(mesh);
        solve.pushLevel=2; solve.peak=9; solve.hardPush=7;
        setResponseSolveState(mesh,solve);
        check(responseSolveState(mesh).pushLevel==2 && responseSolveState(mesh).peak==9 &&
              responseSolveState(mesh).hardPush==7,"mesh response push and effect replay access");
        const auto solveTuning=exchangeResponseSolveTuning({100,2,3,0.25f,10,4,0,5});
        const auto changedSolveTuning=exchangeResponseSolveTuning(solveTuning);
        check(changedSolveTuning.frictionScale==2 && changedSolveTuning.wheelAlongNormal==0 &&
              changedSolveTuning.hardPushLevel==5,"mesh response solve tuning exchange");
        world::ResponsePhysics cold;
        auto coldState=responseSolveState(cold);
        coldState.pushLevel=std::numeric_limits<int>::min(); coldState.hardPush=17;
        setResponseSolveState(cold,coldState);
        // ELF 08365AF5..08365AF9 returns before touching the disabled response.
        cold.setEnabled(false); cold.solveImpulse(nullptr);
        check(responseSolveState(cold).pushLevel==std::numeric_limits<int>::min() &&
              responseSolveState(cold).hardPush==17,"disabled mesh response preserves solve state");
        // ELF 08365B1B DEC wraps INT_MIN to INT_MAX; 08365B31..08365B45 clamps to three.
        // With no positional correction, 0836660A skips all node/service calls.
        cold.setEnabled(true); cold.solveImpulse(nullptr);
        check(responseSolveState(cold).pushLevel==3 && responseSolveState(cold).hardPush==0,
              "mesh response wraps and clamps push countdown without a contact");
        const auto frictionTuning=exchangeResponseFrictionTuning({0.8f,1.2f,1,1,5,1,1,0,3,0,false});
        exchangeResponseFrictionTuning(frictionTuning);
        // Reuse the passing particle-lifetime helper's scoped template manager:
        // ObjectTemplate::makeScript requires it even for an unnamed template.
        ParticleLifetimeFixture scriptEnvironment(environmentDistribution);
        struct EngineScriptTemplate : world::EngineTemplate {
            using EngineTemplate::m_trackTurnLowAmplitude;
            using EngineTemplate::m_trackTurnLowOffset;
            using EngineTemplate::m_trackTurnHighAmplitude;
            using EngineTemplate::m_trackTurnHighOffset;
            using EngineTemplate::m_trackTurnAcceleration;
            using EngineTemplate::m_trackTurnSpeed;
        } scriptTemplate;
        scriptTemplate.m_trackTurnLowAmplitude=scriptTemplate.m_trackTurnLowOffset=
            scriptTemplate.m_trackTurnHighAmplitude=scriptTemplate.m_trackTurnHighOffset=
            scriptTemplate.m_trackTurnAcceleration=scriptTemplate.m_trackTurnSpeed=
            std::numeric_limits<float>::quiet_NaN();
        auto* engineStream=new io::MemStream;
        engineStream->setMaxSize(16384);
        check(scriptTemplate.makeScript(static_cast<io::IMemStream*>(engineStream)),"engine unordered script write");
        const std::string engineScript(static_cast<const char*>(engineStream->getPtr()),engineStream->getSize());
        // ELF 082A4EE6..082A4FC0: JB emits all six unordered epsilon differences.
        for (const char* field : {"trackTurnLowAmplitude","trackTurnLowOffset","trackTurnHighAmplitude",
                                 "trackTurnHighOffset","trackTurnAcceleration","trackTurnSpeed"})
            check(engineScript.find(std::string("ObjectTemplate.")+field+" ")!=std::string::npos,
                  "engine unordered track-turn difference is emitted");
        engineStream->release();
        world::EngineTemplate engineTemplate;
        engineTemplate.setEngineType(0xc0);
        engineTemplate.m_numberOfGears=3;
        engineTemplate.m_torque=1;
        float* gears=engineGearSamples(engineTemplate);
        float* torque=engineTorqueSamples(engineTemplate);
        for (int i=0;i<102;++i) { gears[i]=0;torque[i]=0; }
        gears[33]=torque[33]=1;gears[34]=torque[34]=2;
        // ELF 082A5EFD..082A5F47 / 082A5F9A..082A5FD4: only the index spills.
        check(bits(bf2x87::store(engineTemplate.getGearRatio(1)))==0x3faaaaabu &&
              bits(bf2x87::store(engineTemplate.getTorque(0x1.555556p-2f)))==0x3faaaab3u,
              "engine curve replay accesses and live interpolation");
        world::CarEngine engine(&engineTemplate);
        engineHeat(engine)=0.25f;
        check(engineHeat(engine)==0.25f,"engine heat replay access");
        setResponseEngineState(engine,{0,0,0.5f,{0,0,0.5f},false,3,7});
        // ELF 082A0727..082A072C multiplies the unspilled gear-one result by 1.2.
        check(bits(engine.getGearRatio(0))==0x3fcccccdu && responseEngineState(engine).feedbackCount==7,
              "car neutral curve return and feedback replay access");
        torque[0]=2;engineTemplate.m_torque=3;engineTorqueClutch(engineTemplate)=1;
        // ELF 082A0651..082A0659 selects zero for positive throttle in neutral.
        check(engine.getCurrentTorque()==0,"car neutral positive throttle produces zero torque");
        setResponseEngineState(engine,{1,0,0.5f,{0,0,0.5f},false,3,7});
        // ELF 082A0601..082A0648 stores .5*.5 before multiplying the curve's six.
        check(engine.getCurrentTorque()==1.5f,"car clutched torque factor store");
        // ELF 082A069C stores the target; 082A06B4 divides by the current live ratio.
        engine.setGearChange(0);
        check(engine.getGearChange()==0 && carGearChangeRatio(engine)==1,"car gear-change live denominator");
        auto control=engineControlState(engine);
        control.running=true; control.timer=0.5f; control.accumulated=0.5f;
        setEngineControlState(engine,control);
        Vec3 accumulated{0,0,0.25f};
        // ELF 082A3041..082A3071: .25*2.5*.5+.5 = .8125.
        engine.accumulate(nullptr,accumulated,0.5f);
        check(accumulated.z==0.8125f && engineControlState(engine).accumulated==0.8125f,
              "engine persistent input accumulation");
        // ELF 082A3335..082A336E: timer reaches zero, running clears, stop delay is .5.
        engine.handleFrameUpdate(0.5f);
        check(!engineControlState(engine).running && engineControlState(engine).timer==0 &&
              engineControlState(engine).stopTimer==0.5f,"engine running timer stop state");
        io::PlayerInput input{};
        engine.handlePlayerInput(nullptr,input,0.5f,0);
        check(responseEngineState(engine).throttle.x==0 && responseEngineState(engine).throttle.z==0,
              "stopped engine clears mapped axes");
        engineTemplate.setEngineType(0x20); engineTemplate.setMaxAngleOfAttack(0);
        control=engineControlState(engine); control.angle=1;
        setEngineControlState(engine,control);
        // ELF 082A379F..082A375F: positive/zero divides to infinity then clamps to one.
        check(engine.getEngineIntensity()==1,"engine intensity live quotient clamp");
        engineTemplate.setEngineType(0xc0);
        setResponseEngineState(engine,{1,0.5f,0.5f,{0,0,0.5f},false,0,0});
        // ELF 0829F50B..0829F514: new-car RPM is multiplied by the .99 inertia.
        engine.revDownEngine(0,0.5f);
        check(responseEngineState(engine).input==0.495f,"new car RPM decay");
        engine.Object::destroy(false);
        auto countdown=responseSolveState(mesh);
        countdown.first.active=countdown.second.active=2;
        countdown.first.timer=countdown.second.timer=0.5f;
        countdown.first.speedSq=countdown.second.speedSq=9;
        setResponseSolveState(mesh,countdown);
        mesh.updateEffect(std::numeric_limits<float>::quiet_NaN());
        countdown=responseSolveState(mesh);
        // ELF 0836E19A..0836E19E / 0836E1F3..0836E1FB: unordered expiry keeps both records.
        check(countdown.first.active==2 && countdown.second.active==2 && countdown.first.speedSq==9 &&
              countdown.second.speedSq==9 && std::isnan(countdown.first.timer) &&
              std::isnan(countdown.second.timer),"mesh effect unordered expiry");
        world::SpringTemplate objectTemplate;
        world::PhysicsSpring spring(&objectTemplate,nullptr);
        setSpringState(spring,{{1,2,3},{4,5,6},7,8,9});
        check(springState(spring).deflection.y==5 && springState(spring).angle==9,
              "spring raw deflection and wheel-angle replay access");
        const auto overrides=exchangeSpringTuning({1,0});
        const auto changedOverrides=exchangeSpringTuning(overrides);
        check(changedOverrides.forceSleeping==1 && changedOverrides.forceAwake==0,
              "spring replay sleep override exchange");
        world::LandingGearTemplate gearTemplate;
        world::RotationalPointResponsePhysics rotationalPoint;
        PointContactState rotationalContact{};
        rotationalContact.depth=7; rotationalContact.normal={0,1,0};
        setPointContactState(rotationalPoint,rotationalContact);
        check(pointContactState(rotationalPoint).depth==7 && pointContactState(rotationalPoint).normal.y==1,
              "rotational point inherited contact replay access");
        world::ResponsePhysicsManager responseManager;
        cachedCollisionObjectsDirty(responseManager)=false;
        responseManager.resetCachedCollisionObjects();
        check(cachedCollisionObjectsDirty(responseManager),"response collision cache replay access");
        world::CollisionManager collisionManager;
        collisionManager.drawForces(true);
        collisionManager.drawPrimitives(true);
        collisionManager.drawForce({1,2,3},{0,0,0},0xffu);
        // ELF 0839B3A3..0839B431: shaft and last-tenth segment, even at zero force.
        check(collisionLines(collisionManager).size()==4 &&
              collisionLines(collisionManager)[0].x==1 && collisionLines(collisionManager)[1].y==2,
              "force debug line replay access");
        world::LandingGear gear(&gearTemplate);
        setLandingGearState(gear,{1,2,true,7});
        check(landingGearState(gear).upDelay==1 && landingGearState(gear).downDelay==2 &&
              landingGearState(gear).up && landingGearState(gear).tick==7,"landing gear replay access");
        world::WingTemplate wingTemplate;
        world::Wing wing(&wingTemplate);
        wingRegulator(wing)=0.25f;
        check(wingRegulator(wing)==0.25f,"wing regulator replay access");
        wingTemplate.m_flapLift=wingTemplate.m_wingLift=wingTemplate.m_regulateToLift=
            wingTemplate.m_wingToRegulatorRatio=std::numeric_limits<float>::quiet_NaN();
        auto* wingStream=new io::MemStream;
        wingStream->setMaxSize(4096);
        check(wingTemplate.makeScript(static_cast<io::IMemStream*>(wingStream)),"wing unordered script write");
        const std::string wingScript(static_cast<const char*>(wingStream->getPtr()),wingStream->getSize());
        // ELF 082AFA8F/082AFAB1/082AFB06/082AFB22: JB emits each unordered difference.
        check(wingScript.find("ObjectTemplate.setWingLift ")!=std::string::npos &&
              wingScript.find("ObjectTemplate.setFlapLift ")!=std::string::npos &&
              wingScript.find("ObjectTemplate.setRegulateToLift ")!=std::string::npos &&
              wingScript.find("ObjectTemplate.setWingToRegulatorRatio ")!=std::string::npos,"wing unordered differences are emitted");
        wingStream->release();
        world::FloatingBundleTemplate floatingTemplate;
        world::FloatingBundle floating(&floatingTemplate);
        floaterAngle(floating)=-50;
        check(floaterAngle(floating)==-50,"floating bundle replay access");
        world::PhysicsFloatingBundle floatingNode(&floatingTemplate,nullptr);
        setFloatingState(floatingNode,{1,2,3});
        check(floatingState(floatingNode).angle==1 && floatingState(floatingNode).offset==2 &&
              floatingState(floatingNode).step==3,"floating physics replay access");
        world::RotorTemplate rotorTemplate;
        world::Rotor rotor(&rotorTemplate);
        setRotorState(rotor,{1,2,3,{4,5,6}});
        check(rotorState(rotor).geometry==1 && rotorState(rotor).timer==2 &&
              rotorState(rotor).speed==3 && rotorState(rotor).rotation.z==6,"rotor replay access");
        gear.Object::destroy(false); wing.Object::destroy(false);
        floating.Object::destroy(false); rotor.Object::destroy(false);
    }
    {
        // Existing material fixtures construct the real manager with owned cells/materials.
        world::MaterialManager materials;
        materials.setDefaultDamage(7);
        check(materials.getDamageMod(1,2)==7,"missing damage cell uses manager default");
        auto* fallback=materials.getCreateCell(1,0);
        fallback->setDamageMod(3);
        check(materials.getDamageMod(1,2)==3,"missing damage cell uses attacker fallback");
        auto* exact=materials.getCreateCell(1,2);
        exact->setDamageMod(-1);
        check(materials.getDamageMod(1,2)==3,"minus-one damage cell uses attacker fallback");
        exact->setDamageMod(std::numeric_limits<float>::quiet_NaN());
        // ELF 0810EDA5/0810EDA7: unordered returns the exact cell, without fallback.
        check(std::isnan(materials.getDamageMod(1,2)),"unordered damage cell bypasses fallback");
        auto* material=materials.createMaterial("surface");
        material->setDamageLoss(std::numeric_limits<float>::quiet_NaN());
        material->setMinDamageLoss(std::numeric_limits<float>::quiet_NaN());
        auto* stream=new io::MemStream;
        stream->setMaxSize(8192);
        check(materials.saveMaterials(static_cast<io::IMemStream*>(stream)),"material script write");
        const std::string script(static_cast<const char*>(stream->getPtr()),stream->getSize());
        // ELF 0810F836/0810FA61 emit unordered != defaults.
        check(script.find("Material.damageLoss ")!=std::string::npos &&
              script.find("Material.minDamageLoss ")!=std::string::npos,"unordered material properties are emitted");
        stream->release();
        materials.setAttMaterial(2); materials.setAttMaterial(1); materials.setDefMaterial(2);
        fallback->setDamageMod(-1);
        stream=new io::MemStream;
        stream->setMaxSize(8192);
        check(materials.saveCells(static_cast<io::IMemStream*>(stream)),"material cell script write");
        const std::string cells(static_cast<const char*>(stream->getPtr()),stream->getSize());
        // ELF 0810FDD8: ordered JAE excludes the unordered damage modifier.
        check(cells.find("MaterialManager.createCell 1 2")!=std::string::npos &&
              cells.find("MaterialManager.damageMod ")==std::string::npos,"unordered cell damage is omitted");
        stream->release();
    }
    {
        // ELF 0x08273D74..0x08273DE7 updates the tick even for a zero ray;
        // 0x0827455B..0x08274578 calls the setter for a missing target.
        world::LPTargetCompTemplate objectTemplate;
        objectTemplate.setTargetSystem(world::TSLaserGuided);
        LaserProbe component(&objectTemplate);
        updateLaserTarget(component,{1,2,3},{1,2,3});
        check(component.calls==0 && laserTargetTick(component)==static_cast<unsigned>(WorldPref::getTickCount()),
              "laser zero ray publishes tick before returning");
        updateLaserTarget(component,{0,0,0},{0,0,1});
        check(component.calls==1,"laser missing target clears lock");
    }
#if DEDICATED && !defined(_MSC_VER)
    {
        RandomDistribution distribution{};
        ProjectileLifetimeFixture fixture(0,distribution);
        TrailProbe trail(fixture.objectTemplate());
        auto state=projectileUpdateState(*fixture.get());
        const auto saved=state;
        state.trail=&trail;
        setProjectileUpdateState(*fixture.get(),state);
        Mat4 frame=Mat4::getIdentity();
        frame.m[5]=-2; // ELF 0x0828577F..0x082857A2 replaces the entire up row.
        fixture.get()->setAbsoluteTransformation(frame);
        fixture.get()->playTrailEffect();
        // ELF 0x082858D0..0x0828592B orders transform, init, message(0,0,false).
        check(trail.phase==3 && trail.transform.m[0]==1 && trail.transform.m[5]==1 &&
              trail.transform.m[10]==1,"trail frame discards original up scale");
        setProjectileUpdateState(*fixture.get(),saved);
    }
    {
        // ELF 0x0828C0C3..0x0828C385: X cross Y = Z and Y cross Z = X;
        // exact unit lengths leave all three rows unchanged.
        Mat4 frame=Mat4::getIdentity();
        rebuildStickyFrame(frame,{0,1,0});
        check(frame.m[0]==1 && frame.m[5]==1 && frame.m[10]==1 &&
              frame.m[1]==0 && frame.m[4]==0,"sticky unit frame");
        // ELF 0x0828C55C..0x0828C5A1: zero plus 0.125*(2,0,-2).
        translateStickyFrame(frame,0.125f,{2,0,-2});
        check(frame.m[12]==0.25f && frame.m[13]==0 && frame.m[14]==-0.25f,
              "sticky translation keeps the original collision normal");
        world::StickyCollisionCompTemplate objectTemplate;
        setStickyCosine(objectTemplate,std::numeric_limits<float>::quiet_NaN());
        auto* stream=new io::MemStream;
        stream->setMaxSize(4096);
        // ELF 0x0828D0EF..0x0828D0F3: JB also emits an unordered angle.
        check(objectTemplate.makeScript(static_cast<io::IMemStream*>(stream)),"sticky unordered script write");
        const std::string script(static_cast<const char*>(stream->getPtr()),stream->getSize());
        check(script.find("ObjectTemplate.collision.maxStickAngle ")!=std::string::npos,
              "sticky unordered angle is emitted");
        stream->release();
    }
    {
        // ELF 0x0835FCBA..0x0835FF45: two adds, trapezoidal position,
        // then all force/impulse accumulators clear after the position callback.
        RandomDistribution distribution{};
        ProjectileLifetimeFixture environment(0,distribution);
        MotionProbe node;
        node.setObject(environment.get());
        // ELF 0x083612C3..0x083612D7 and 0x083765C3..0x083765D7: one final float store.
        const unsigned dragInputBits=0x3ccce093u;
        float dragInput; std::memcpy(&dragInput,&dragInputBits,sizeof(dragInput));
        world::SoldierPhysicsNode soldierNode;
        const auto soldierTuning=exchangeSoldierTuning({1,0.5f,-1});
        const auto changedSoldierTuning=exchangeSoldierTuning(soldierTuning);
        check(changedSoldierTuning.damping==1 && changedSoldierTuning.waterDamping==0.5f,
              "soldier tuning replay handle exchange");
        check(bits(node.getDragMod(dragInput))==0x3fccd437u &&
              bits(soldierNode.getDragMod(dragInput))==0x3fccd437u,"ELF drag modifier live expression");
        soldierPositionalFriction(soldierNode)={3,4,5}; soldierFrictionCount(soldierNode)=7;
        check(soldierPositionalFriction(soldierNode).y==4 && soldierFrictionCount(soldierNode)==7,
              "soldier drag replay raw friction access");
        world::ForceObjectTemplate forceTemplate;
        setForceSettings(forceTemplate,{64,0,{0,0,0},0,0,false,false,false});
        world::ForceObject forceObject(&forceTemplate);
        forceInput(forceObject)=0.25f; forceDeadline(forceObject)=42;
        check(forceInput(forceObject)==0.25f && forceDeadline(forceObject)==42,
              "force input and deadline replay access");
        forceObject.Object::destroy(false);
        physicsRotationalSpeed(node)={1,2,3}; physicsUnderWater(node)=0.375f;
        check(physicsRotationalSpeed(node).y==2 && physicsUnderWater(node)==0.375f,
              "raw rigid-body rotational speed and underwater replay access");
        physicsRotationalSpeed(node)={0,0,0}; physicsUnderWater(node)=0;
        const auto tuning=exchangePhysicsTuning({1,0.5f,0.5f,1,0.1f});
        setPhysicsMotion(node,{{2,4,6},{1,2,3},{0,0,0},{-1,-1,-1},{1,0,-1},{4,5,6},true,false});
        node.updatePositionalPhysics(0.5f);
        const auto state=physicsMotion(node);
        check(node.adds==2 && node.positions==1 && node.position.x==11.25f &&
              node.position.y==22.25f && node.position.z==33.25f,"rigid-body positional integration");
        check(state.acceleration.x==0 && state.friction.x==0 && state.localLinear.y==0 &&
              state.localAngular.z==0 && state.integration.x==2.5f,"rigid-body consumed accumulators");
        exchangePhysicsTuning(tuning);
    }
    {
        RandomDistribution distribution{};
        ProjectileLifetimeFixture environment(0,distribution);
        world::BasicPhysicsSystem system;
        system.setGravity(-2);
        IBase* const previous=world::basicPhysicsSystem;
        world::basicPhysicsSystem=&system;
        PhysicsTickProbe node;
        node.setObject(environment.get());
        node.setSleepiness(-1);
        node.setGravityModifier(0.5f);
        node.setHasContact(true);
        node.setIsInAir(false);
        setPhysicsMotion(node,{{0,0,0},{0,3,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},true,true});
        // ELF 0x0835D870..0x0835D8CF: platform integration helpers return;
        // the tick still adds gravity and resets contact/airborne state.
        node.updatePhysics(0.5f);
        check(physicsMotion(node).acceleration.y==2 && !node.getHasContact() && node.getIsInAir() &&
              node.adds==0 && node.positions==0,"rigid-body platform tick retains gravity ordering");
        world::basicPhysicsSystem=previous;
    }
    {
        RandomDistribution distribution{};
        ProjectileLifetimeFixture environment(0,distribution);
        PointObjectProbe object(environment.get()->getTemplate());
        world::PointPhysicsNode node;
        node.setObject(&object);
        const float speed=1.0f+std::ldexp(1.0f,-23);
        setPointMotion(node,{{speed,speed,speed},{0,0,0},{0,0,0},{0,0,0},
                            {0,0,0},{0,0,0},true,0,1,1,0});
        // ELF 08362AD6..08362B0E: (1+2^-23)*(1-2^-24)-1 stays live
        // until the position store, giving 2^-24-2^-47 rather than zero.
        node.updatePositionalPhysics(1.0f-std::ldexp(1.0f,-24));
        check(bits(object.position.x)==0x337FFFFEu && bits(object.position.y)==0x337FFFFEu &&
              bits(object.position.z)==0x337FFFFEu,"point live displacement before position sum");
        auto state=pointMotion(node);
        object.position={1,1,1};
        const float old=std::ldexp(1.0f,-25)*(1.0f+std::ldexp(1.0f,-23));
        state.previousPosition={old,old,old};
        setPointMotion(node,state);
        // ELF 08362B9C..08362BBB multiplies the unrounded differences by 30.
        node.postFrameUpdate();
        state=pointMotion(node);
        check(state.absoluteSpeed.x==30 && state.absoluteSpeed.y==30 && state.absoluteSpeed.z==30,
              "point measured speed retains differences");
        GravityProbe system;
        system.point=&node;
        IBase* const previous=world::basicPhysicsSystem;
        world::basicPhysicsSystem=&system;
        // ELF 08362862..0836286B loads modifier/accumulation after the callback.
        node.updatePhysics(0);
        check(pointMotion(node).acceleration.y==6.5f,"point gravity callback precedes field loads");
        // ELF 08362740..083627E9: full reset copies owner position and clears
        // underwater state; partial reset uses the gravity callback's new modifier.
        node.PointPhysicsNode::reset(true);
        state=pointMotion(node);
        check(state.speed.x==0 && state.acceleration.y==0 && state.underWater==0 &&
            state.previousPosition.x==object.position.x,"point full reset state and position");
        node.PointPhysicsNode::reset(false);
        check(pointMotion(node).acceleration.y==6,"point partial reset gravity callback");
        world::RotationalPointPhysicsNode rotational;
        rotational.setObject(&object);
        setPointMotion(rotational,{{0,0,0},{0,0,0},{0,0,0},{0,0,0},
                                   {0,0,0},{0,0,0},true,0,1,1,0});
        system.point=&rotational;
        // ELF 08372EAB..08372EB4 uses the same callback/load ordering.
        rotational.updatePhysics(0);
        check(pointMotion(rotational).acceleration.y==6.5f,"rotational point gravity callback precedes field loads");
        world::basicPhysicsSystem=previous;
    }
    {
        world::RotationalPointPhysicsNode node;
        const float mass=1.5f-std::ldexp(1.0f,-23);
        setPointMotion(node,{{0,0,0},{0,0,0},{0,0,0},{0,0,0},
                            {0,0,0},{0,0,0},true,0,mass,1,0});
        setPointAngularMotion(node,{{0,0,0},{10,0,0},{0,0,0},{-1,-1,-1},{0,0,0},7});
        // ELF 08373077..083730ED: delta X is 1000.000019868..., whose
        // float copy is 1000. The live square exceeds 1,000,000 and is rejected.
        node.updateRotationalPhysics(1);
        const auto state=pointAngularMotion(node);
        check(state.speed.x==0 && state.integration.x==0 && state.acceleration.x==0 &&
              state.counter==0,"rotational point rejects live excessive delta");
    }
    {
        AngularProbe node;
        Mat4 basis{};
        basis.m[0]=basis.m[1]=1;
        // ELF 08360355..08360386 / 08360A44..08360A79: the force dot uses
        // x=1+2^-30, y=-1, z=0 without narrowing x. Length is 2; result is 2^-31.
        const auto projected=physicsAngularProjection(
            bf2x87::add(bf2x87::wide(1),bf2x87::wide(std::ldexp(1.0f,-30))),
            bf2x87::wide(-1),bf2x87::wide(0),basis,0,true);
        check(projected.x==std::ldexp(1.0f,-31) && projected.y==std::ldexp(1.0f,-31) &&
              projected.z==0,"rigid-body projection retains force sum");
        setPhysicsMotion(node,{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{1,2,3},true,false});
        setPhysicsAngularMotion(node,{{0,0,0},{0,0,0},{0,0,0},{0,0,0},{1,1,1},7});
        node.matrix.m[8]=std::numeric_limits<float>::quiet_NaN();
        // ELF 0836016A..0836016D and 083603BD..083603C0 take JB on unordered:
        // the projection divides by the NaN length instead of publishing zero.
        node.updateRotationalPhysics(0.5f);
        const auto state=physicsAngularMotion(node);
        check(node.adds==2 && std::isnan(state.speed.x) && state.counter==0 && state.friction.x==0,
              "rigid-body unordered axis projects instead of zeroing");
    }
    {
        world::HeightmapEditable terrain;
        terrain.setSize(3,3);
        terrain.setBitResolution(8);
        terrain.setScale({1,2,1});
        // ELF 0838BDDA/0838BDDE replaces the argument before 0838BF90 loads its byte.
        check(terrain.createHeightData(300),"editable flat grid allocation");
        const auto* data=static_cast<unsigned char*>(terrainHeightData(terrain));
        check(data && data[0]==0x96 && data[8]==0x96,"editable byte heights use truncated quotient");
        // ELF 0838CA16..0838CA75 and 0838CB14..0838CB31: round and
        // clamp the sample, then select the upper-left grid corner.
        terrain.setHeightInLocalCoords(0,0,151.5f,3);
        check(terrain.getHeightFromGrid(0,0)==152,"0838CA27 stored half-height rounding");
        terrain.setHeightInLocalCoords(.5f,.5f,200,3);
        check(terrain.getHeightFromGrid(0,0)==152,"0838CAC5..0838CAD7 interior edits are refused");
        terrain.setHeightInLocalCoords(0,0,std::numeric_limits<float>::quiet_NaN(),3);
        check(terrain.getHeightFromGrid(0,0)==0,"0838CB5D invalid height conversion narrows integer indefinite");
        // The shipped destructor does not own this edit-buffer cleanup.
        delete[] terrainEditBuffer(terrain);
    }
    {
        RandomDistribution distribution{};
        ProjectileLifetimeFixture environment(0,distribution);
        world::HeightmapCluster terrain;
        terrainTileSize(terrain)=std::numeric_limits<float>::quiet_NaN();
        // ELF 08386EF7/08386F0A: invalid CVTTSS2SI is INT_MIN; IMUL wraps.
        check(terrain.getHeightmapSize()==std::numeric_limits<int>::min(),"terrain invalid size conversion");
        terrain.setClusterSize(3);
        check(terrain.getWorldSize()==std::numeric_limits<int>::min(),"terrain world size low-word multiply");
    }
#endif
    {
        // ELF 0x0827D740..0x0827D955: powf(i+1,0)=1, stored divisor=1;
        // go-back values 2,-1,-1,-1,-1 have live totals 2/-4 and scale 0.5.
        world::SoldierBasedRecoilCompTemplate objectTemplate;
        setSoldierRecoilGraph(objectTemplate,4,0,4,true);
        calculateSoldierRecoilGraph(objectTemplate);
        check(objectTemplate.getRecoilGraph()==std::vector<float>({-1,-1,-1,-1}),
              "soldier recoil complete forward graph");
        const std::vector<float> expected{4,-1,-1,-1,-1};
        check(objectTemplate.getRecoilGraphGoBack()==expected,"soldier recoil go-back reduction");
        setSoldierRecoilGraph(objectTemplate,1,0,2,false);
        calculateSoldierRecoilGraph(objectTemplate);
        check(objectTemplate.getRecoilGraph()==std::vector<float>({-2})
              && objectTemplate.getRecoilGraphGoBack()==expected,
              "soldier recoil disabled go-back retains old vector");
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x08295F50..0x08296149: arrival=5/5=1; prediction=(1*2)*0.5+5=6.
        const auto follow=followIntermediates({1,2,3},{4,2,7},{5,2,8},{0,0,5},{2,0,0},0.5f);
        check(follow.initialDirection.x==3 && follow.initialDirection.z==4
              && follow.arrivalTime==1 && follow.predictedPosition.x==6
              && follow.direction.x==5 && follow.direction.z==5
              && bits(follow.distance)==0x40E24630u,"follow prediction intermediates");
        const auto absent=followIntermediates({1,2,3},{4,2,7},{99,99,99},{0,0,0},{99,99,99},nanf(""),false);
        check(absent.direction.x==3 && absent.direction.z==4 && absent.distance==5,
              "ELF 08295FD3 node-absent follow bypasses prediction and velocity roots");
#endif
    }
    {
        world::WeaponBasedRecoilCompTemplate objectTemplate;
        world::WeaponBasedRecoilComp object(&objectTemplate);
        object.setObject(nullptr); object.WeaponComp::init(nullptr);
        setWeaponRecoilState(object,{{1,2,3},1,1});
        setWeaponRecoilPeriods(objectTemplate,0.1f,0.2f);
        const auto oldTick=WorldPref::getTickCount();
        const auto oldTime=WorldPref::getWorldTime();
        WorldPref::resetTickCount(42);
        world::WeaponFireEvent event{};
        object.postFire(event);
        const auto state=weaponRecoilState(object);
        // Hand-derived from ELF 0x0827EB07..0x0827EB73, not a retail recording:
        // trunc((0.1f*30)*0.5)=1,
        // trunc(30*0.2f)=6, added to the first deadline.
        check(state.recoilEnd==43 && state.returnEnd==49 && state.savedPosition.y==2,
              "weapon recoil cumulative deadlines with null owner");
        setWeaponRecoilPeriods(objectTemplate,std::numeric_limits<float>::quiet_NaN(),
                              std::numeric_limits<float>::infinity());
        object.postFire(event);
        const auto indefinite=weaponRecoilState(object);
        check(indefinite.recoilEnd==42 && indefinite.returnEnd==42,
              "weapon recoil FISTP qword indefinite low words");
        WorldPref::resetTickCount(oldTick); WorldPref::resetWorldTime(oldTime);
    }
    {
        RandomDistribution distribution{};
        FireDelayFixture fixture(1,distribution);
        struct Stamp { unsigned int tick=0; bool giving=true; } stamp;
        RefillPlayerFixture player([](void* p,unsigned int tick,bool giving) {
            auto& s=*static_cast<Stamp*>(p); s.tick=tick; s.giving=giving;
        },&stamp);
        fixture.playerAnswer(player.get());
        bool server=false;
        CoolingFixture logic([](void* p) { return *static_cast<bool*>(p); },&server);
        world::DefaultAmmoCompTemplate objectTemplate;
        objectTemplate.setNrOfMags(1); objectTemplate.setMagSize(10);
        world::DefaultAmmoComp object(&objectTemplate);
        object.setObject(fixture.owner()); object.WeaponComp::init(fixture.owner());
        AmmoState input{}; input.magazines={0};
        const auto oldTick=WorldPref::getTickCount();
        const auto oldTime=WorldPref::getWorldTime();
        WorldPref::resetTickCount(17);
        setAmmoState(object,input); object.refillPercent(100.0f,false);
        // ELF 0x082574E1..0x08257515: nonserver omits player stamp.
        check(player.calls()==0 && logic.calls()==1,"refill linked player on nonserver");
        server=true; setAmmoState(object,input); object.refillPercent(100.0f,false);
        check(player.calls()==1 && stamp.tick==17 && !stamp.giving && logic.calls()==2,
              "refill linked player stamped after server query");
        WorldPref::resetTickCount(oldTick); WorldPref::resetWorldTime(oldTime);
    }
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x0828EE35..0x0828EE66 scales the original, non-unit normal.
        const Vec3 pushed = detonationOffset(Vec3{1,0,0},Vec3{2,0,0},0,500,0,0.125f);
        check(pushed.x==1.25f && pushed.y==0 && pushed.z==0,
              "detonation push-out retains the non-unit collision normal");
        // ELF 0x08281C20..0x08281C47 / 0x08281F56..0x08281F80:
        // vertical tracer directions select fixed, oppositely signed up rows.
        Vec3 direction{0,2,0}, right{-7,-7,-7}, up{-7,-7,-7};
        check(projectileTracerBasis(direction,right,up) && direction.y==1 &&
              right.x==1 && right.y==0 && right.z==0 && up.x==0 && up.y==0 && up.z==-1,
              "projectile upward tracer basis");
        direction={0,-2,0};
        check(projectileTracerBasis(direction,right,up) && direction.y==-1 && up.z==1,
              "projectile downward tracer basis");
        // ELF 0x08281E9D..0x08281EEC: equality calls the acceleration setter;
        // a lower cap does not. No output argument is written on refusal.
        Vec3 acceleration{-7,-7,-7};
        check(projectileAcceleration(Vec3{0,0,2},Vec3{0,0,1},2,3,acceleration) &&
              acceleration.x==0 && acceleration.y==0 && acceleration.z==3,
              "projectile acceleration accepts cap equality");
        acceleration={-7,-7,-7};
        check(!projectileAcceleration(Vec3{0,0,2},Vec3{0,0,1},1,3,acceleration) &&
              acceleration.x==-7 && acceleration.y==-7 && acceleration.z==-7,
              "projectile acceleration refuses a lower cap without a write");
#endif
        RandomDistribution distribution{};
        ProjectileLifetimeFixture fixture(0.0f,distribution);
        PositionQueries queries;
        MovingTarget target(fixture.objectTemplate(),queries);
        fixture.positionAnswers([](void* p)->const Vec3& {
            auto& q=*static_cast<PositionQueries*>(p); ++q.positions; return q.owner;
        },[](void* p) {
            auto& q=*static_cast<PositionQueries*>(p); ++q.materials;
            q.owner.x=30.0f; return 7;
        },&queries);
        world::DefaultDetonationCompTemplate objectTemplate;
        objectTemplate.setEndEffect(fixture.objectTemplate());
        objectTemplate.setWaterEndEffect(fixture.objectTemplate());
        objectTemplate.setDetonateDistanceToTarget(1.0f);
        {
            DetonationProbe object(&objectTemplate);
            object.init(fixture.get()); object.setTargetObject(&target);
            object.updateComponent(std::numeric_limits<float>::quiet_NaN(),0);
            // ELF 0x0828DF34..0x0828DF43; PE 0x618DD3 / 0x5B7EC3: unordered returns.
            check(object.calls==0 && queries.positions==0,"detonation NaN poll timer returns");
        }
        {
            DetonationProbe object(&objectTemplate);
            object.init(fixture.get()); object.setTargetObject(&target);
            object.updateComponent(1.0f,0);
            // ELF 0x0828E122..0x0828E218: first copy survives target mutation;
            // second copy precedes material mutation and supplies detonate.
            check(object.calls==1 && object.at.x==10.0f && object.material==7 &&
                  queries.positions==2 && queries.materials==1,"detonation fresh copied position before material");
        }
        {
            DetonationProbe object(&objectTemplate);
            object.init(fixture.get());
            setDetonationState(object,{0.125f,0.25f,true,0.5f});
            const auto state = detonationState(object);
            check(state.pollTimer==0.125f && state.triggerTimer==0.25f &&
                  state.radiusTriggered && state.armingTimer==0.5f,"detonation state setters cover four retail fields");
            // ELF 0x0828E3A5..0x0828E3B1 refuses a null candidate before any callbacks.
            check(!checkDetonationTarget(object,nullptr),"detonation trigger refuses a null target");
            auto* expired = new MovingTarget(fixture.objectTemplate(),queries);
            object.setTargetObject(expired);
            delete expired;
            queries = PositionQueries{};
            setDetonationState(object,{0,0,false,0});
            object.updateComponent(1.0f,0);
            // ELF 0x0828DF5D..0x0828DF6B skips proximity queries when the weak target expired.
            check(object.calls==0 && queries.positions==0 && queries.materials==0,
                  "detonation update ignores a dangling target handle");
        }
        fixture.positionAnswers(nullptr,nullptr,nullptr);
        fixture.objectTemplate()->m_minDamage=5.0f;
        fixture.objectTemplate()->m_distToStartLoseDamage=1.0f;
        fixture.objectTemplate()->m_distToMinDamage=std::numeric_limits<float>::quiet_NaN();
        fixture.get()->setStartPos({0,0,0});
        // ELF 0x082849F7 JBE; PE 0x6129C1 / 0x5B1B81 FCOMP/TEST AH,41/JNE.
        check(std::isnan(fixture.get()->getDamage({2,0,0})),"damage interpolates on unordered minimum range");
        world::DefaultFollowCompTemplate followTemplate;
        world::DefaultFollowComp follow(&followTemplate);
        follow.init(fixture.get());
        target.position={std::numeric_limits<float>::quiet_NaN(),0,1};
        // ELF 0x0829646D..0x08296475 JBE zeros both turns on unordered local z.
        const bool followed=followTarget(follow,&target);
        const auto turns=followState(follow);
        check(!followed && bits(turns.yaw)==0 && bits(turns.pitch)==0,
              "follow unordered local direction does not rotate");
    }
    {
        // Hand-derived expectations from ELF 0x082969E6..0x08296D75,
        // not retail recordings. Zero products and unordered branches are observable.
        Mat4 frame = Mat4::getIdentity();
        frame.m[8] = 3.0f; frame.m[9] = 0.0f; frame.m[10] = 4.0f;
        frame.m[3] = 7.0f; frame.m[7] = 8.0f; frame.m[11] = 9.0f;
        frame.m[12] = 10.0f; frame.m[13] = 11.0f; frame.m[14] = 12.0f;
        const Mat4 original = frame;
        followHorizontalBasis(frame);
        check(bits(frame.m[0])==bits(0.8f) && bits(frame.m[2])==bits(-0.6f) &&
              frame.m[1]==0.0f && frame.m[4]==0.0f && frame.m[5]==1.0f && frame.m[6]==0.0f,
              "follow basis scales stored cross rows by live reciprocal");
        for (unsigned int i=0; i<16; ++i)
            if (i!=0 && i!=1 && i!=2 && i!=4 && i!=5 && i!=6)
                check(bits(frame.m[i])==bits(original.m[i]),"follow basis preserves other lanes");
        frame = Mat4::getIdentity();
        frame.m[8] = 0.0f; frame.m[9] = 1.0f; frame.m[10] = 0.0f;
        followHorizontalBasis(frame);
        check(frame.m[0]==0 && frame.m[1]==0 && frame.m[2]==0 &&
              frame.m[4]==0 && frame.m[5]==0 && frame.m[6]==0,"follow vertical basis degenerates to zero");
        frame = Mat4::getIdentity();
        frame.m[9] = std::numeric_limits<float>::infinity();
        followHorizontalBasis(frame);
        check(std::isnan(frame.m[0]) && std::isnan(frame.m[1]) && std::isnan(frame.m[2]) &&
              std::isnan(frame.m[4]) && std::isnan(frame.m[5]) && std::isnan(frame.m[6]),
              "follow basis keeps zero times infinity and normalizes unordered length");
    }
    {
        RandomDistribution distribution{};
        FireDelayFixture weapon(1,distribution);
        ProjectileLifetimeFixture projectile(0,distribution);
        struct Throw : world::ThrownFireComp {
            Mat4 origin=Mat4::getIdentity();
            explicit Throw(world::ThrownFireCompTemplate* t) : ThrownFireComp(t) {}
            const Mat4& getProjectileOrigin() const override { return origin; }
        };
        world::ThrownFireCompTemplate objectTemplate;
        objectTemplate.setBatchSize(0); // Base launch still runs; no projectile creation in this fixture.
        objectTemplate.setRandomRotationSpeed(4.0f);
        objectTemplate.setProjectileStartRotation({0,0,0});
        Throw object(&objectTemplate);
        object.setObject(weapon.owner()); object.WeaponComp::init(weapon.owner());
        weapon.ownerTemplate()->m_velocity=10.0f;
        object.getFiredProjectiles()->push_back(projectile.get());
        setThrownStrength(object,0.5f);
        const auto savedSeed=projectile.get()->getObjectId();
        setThrownProjectileSeed(*projectile.get(),0x80000001u);
        projectile.resetSpeedArguments();
        const bool result=launchThrown(object);
        Vec3 speed{},spin{};
        // ELF 0x0826F977..0x0826F9DF: direction*10, then strength*0.5 + (0,+0,0).
        // 0x0826FA59..0x0826FC36 masks seed to 1; draws 630360016,1549035330;
        // ceil(4*u) is 2,3, so stored spin is (0,-1,1.5). No +0x10 writeback.
        check(!result && projectile.lastSpeedArgument(speed) && speed.x==0 && speed.y==0 && speed.z==5,
              "thrown launch executes base refusal then live strength tail");
        check(projectile.lastRotationArgument(spin) && bits(spin.x)==0 && spin.y==-1 && spin.z==1.5f &&
              projectile.get()->getObjectId()==0x80000001u,"thrown local seed mask and double ceil");
        setThrownProjectileSeed(*projectile.get(),savedSeed);
    }
    {
        RandomDistribution distribution{};
        FireDelayFixture fixture(1,distribution);
        bool answer=false;
        CoolingFixture logic([](void* p) { return *static_cast<bool*>(p); },&answer);
        fixture.ownerTemplate()->m_coolDownPerSec=0.25f;
        const auto tick=WorldPref::getTickCount();
        const auto time=WorldPref::getWorldTime();
        WorldPref::resetTickCount(30);
        setWeaponHeat(*fixture.owner(),{0.0f,1.0f,0});
        fixture.owner()->coolWeapon(0.0f);
        auto state=weaponHeat(*fixture.owner());
        // ELF 0x08254805..0x08254843 leaves baseline/tick on refusal.
        check(state.heat==0.75f && state.baseline==1.0f && state.tick==0 && logic.calls()==1,
              "cooling caller supplied nonserver response");
        answer=true;
        fixture.owner()->coolWeapon(0.0f);
        state=weaponHeat(*fixture.owner());
        // ELF 0x08254850..0x08254861 commits baseline/tick after true.
        check(state.heat==0.75f && state.baseline==0.75f && state.tick==30 && logic.calls()==2,
              "cooling caller supplied server response");
        WorldPref::resetTickCount(tick); WorldPref::resetWorldTime(time);
    }
    {
        struct Calls { std::vector<unsigned int> slots; int count=0,index=-1,rounds=-1,mags=-1; } calls;
        AmmoLinkFixture link([](void* p,unsigned int index,int rounds) {
            auto& c=*static_cast<Calls*>(p); c.slots.push_back(0x50); ++c.count; c.index=index; c.rounds=rounds;
        },[](void* p,int mags) {
            auto& c=*static_cast<Calls*>(p); c.slots.push_back(0x9c); ++c.count; c.mags=mags;
        },&calls);
        world::DefaultAmmoCompTemplate objectTemplate;
        objectTemplate.setNrOfMags(2); objectTemplate.setMagSize(10);
        world::DefaultAmmoComp object(&objectTemplate);
        AmmoState state{}; state.magazines={2}; state.linkedWeapon=link.get();
        setAmmoState(object,state);
        // ELF 0x082575E3/0x08257607: +0x9C(size), then +0x50(0,mag[0]).
        check(object.refillAbsolute(1,false)==0 && calls.count==2 && calls.slots[0]==0x9c &&
            calls.slots[1]==0x50 && calls.mags==2 && calls.index==0 && calls.rounds==2,
            "ammo linked weapon callbacks and order");
    }
    {
        float ability=0.7f;
        ReplenishingFixture fixture([](void* p) { return *static_cast<float*>(p); },&ability);
        fixture.objectTemplate()->setNrOfMags(20); fixture.objectTemplate()->setAbilityCost(0.1f);
        AmmoState state{}; state.magazines={1}; setAmmoState(*fixture.get(),state);
        // Hand-derived from ELF 0x0825B25A..0x0825B288, not a retail recording:
        // trunc(1/float(0.1))+1 = 10.
        check(fixture.get()->getMaxNrOfMags()==10 && fixture.abilityCalls()==0,"replenishing max magazines");
        // ELF 0x0825B2ED..0x0825B318: store(float(0.7)/float(0.1)+1-1) = 7.
        check(fixture.get()->getMagVectorSize()==7 && fixture.abilityCalls()==1,"replenishing supplied ability");
    }
    {
        world::SoldierDeviationCompTemplate objectTemplate;
        objectTemplate.setMinDev(1.0f);
        world::SoldierDeviationComp object(&objectTemplate);
        object.setObject(nullptr);
        object.WeaponComp::init(nullptr);
        const float base[4] = {0.0f,16777216.0f,0.0f,0.0f};
        setDeviationFields(&object,base);
        setSoldierDeviationState(object,{0.0f,-16777216.0f,0.0f,1.0f,1.0f,false,0.0f});
        // ELF 0x0825E060..0x0825E07A adds 2^24 + 1 - 2^24
        // before its first store. The no-owner path still computes the sum.
        object.updateDeviation(io::PlayerInput{},false,true);
        check(object.getDeviation()==1.0f,"soldier deviation live total");
        objectTemplate.setFireDevMax(16777216.0f); objectTemplate.setTurnDevMax(0.0f);
        objectTemplate.setSpeedDevMax(0.0f); objectTemplate.setMiscDevMax(0.0f);
        objectTemplate.setDevModStand(1.0f);
        // ELF 0x0825E56A..0x0825E579 returns the live sum, not a float store.
        // Hand-derived extended-return expectation, not a retail recording.
#if DEDICATED && !defined(_MSC_VER)
        check(object.getMaxDeviationExtended()==bf2x87::wide(16777217) &&
              object.getMaxDeviation()==16777216.0f,"soldier maximum register and stored widths");
#endif
    }
    {
        world::DefaultAmmoCompTemplate objectTemplate;
        world::DefaultAmmoComp object(&objectTemplate);
        AmmoState input{};
        input.magazines = {3,30};
        setAmmoState(object,input);
        objectTemplate.setAutoReload(true);
        setAmmoTicks(objectTemplate,60,0,0,60);
        const auto oldTick = WorldPref::getTickCount();
        const auto oldTime = WorldPref::getWorldTime();
        WorldPref::resetTickCount(30);
        // ELF 0x08257C8B..0x08257CFD: float(60-30)/(60+60).
        check(object.getTotalReloadTimeLeftInPercent()==0.25f,"ammo total reload ratio");
        setAmmoTicks(objectTemplate,0x7fffffff,0,0,0x7fffffff);
        WorldPref::resetTickCount(0x7ffffffe);
        // ELF FILDLL zero extends both denominator words before FADDP.
        check(bits(object.getTotalReloadTimeLeftInPercent())==0x2f800000u,
              "ammo denominator does not wrap as an integer");
        WorldPref::resetTickCount(0x80000000u);
        check(bits(object.getTotalReloadTimeLeftInPercent())==0,"ammo unsigned expired deadline");
        check(ammoState(object).magazines==input.magazines,"ammo progress preserves magazines");
        input.reloadDone=30; input.reloadState=static_cast<world::ReloadState>(3);
        setAmmoState(object,input); setAmmoTicks(objectTemplate,60,0,0,0);
        WorldPref::resetTickCount(31);
        // ELF 0x08257C54..0x08257C75: unsigned(30-31)/unsigned(60).
        check(bits(object.getReloadTimeLeftInPercent())==0x4c888889u,"ammo wrapped reload numerator");
        WorldPref::resetTickCount(oldTick);
        WorldPref::resetWorldTime(oldTime);
    }
    {
        RandomDistribution distribution{};
        ProjectileLifetimeFixture fixture(0.0f,distribution);
        const auto time=WorldPref::getWorldTime();
        fixture.objectTemplate()->m_timeToRemoveTK=0.1f;
        WorldPref::resetWorldTime(0.1);
        // ELF 0x08284357..0x0828436B: double 0.1 is below float 0.1.
        check(fixture.get()->canTK(),"team kill window compares double world time");
        fixture.inputs(1.0f,distribution);
        WorldPref::resetWorldTime(std::ldexp(1.0,-25));
        // ELF 0x08284498..0x082844AF: template 1 + RandomDistribution default 1,
        // then subtract 2^-25 live. Only the public float accessor rounds to 2.
#if DEDICATED && !defined(_MSC_VER)
        check(fixture.get()->getTimeToLiveExtended()==bf2x87::sub(bf2x87::wide(2),
                  bf2x87::wide(std::ldexp(1.0,-25))) && fixture.get()->getTimeToLive()==2.0f,
              "projectile lifetime register and float widths");
#endif
        WorldPref::resetWorldTime(time);
        fixture.resetSpeedArguments();
        Vec3 argument;
        check(fixture.speedArgumentCount()==0 && !fixture.lastSpeedArgument(argument),"speed capture reset");
        fixture.physics()->setPositionalSpeed(Vec3{0.0000001f,2.0f,3.0f});
        fixture.physics()->setPositionalSpeed(Vec3{4.0f,5.0f,6.0f});
        check(fixture.speedArgumentCount()==2 && fixture.lastSpeedArgument(argument) && argument.x==4.0f,
              "speed capture counts calls after reset");
    }
    {
        // Hand-derived expectations, not retail recordings.
        // ELF 0x082A10F7..0x082A120E: stored speed threshold, reload
        // after the query, signed turn store and three FADD components.
        TrackedFrictionInput input{1.0f,2,3.0f,1.0f,6.0f,3,4.0f,0.5f,1.0f,1.0f,{-0.0f,2.0f,-0.0f}};
        Vec3 output{9.0f,9.0f,9.0f};
        check(trackedFriction(input,output) && bits(output.x)==0 &&
              output.y==6.0f && bits(output.z)==0,"tracked friction reload and FADD zero lanes");
        input.nextInput=-1.0f;
        check(trackedFriction(input,output) && output.y==-2.0f,"tracked friction reverse turn");
        input.rotationalSpeedY=1.5f;
        check(!trackedFriction(input,output) && output.y==-2.0f,"tracked friction strict stored threshold");
        input.rotationalSpeedY=1.0f;
        const auto stored=trackedFrictionState(input);
        check(stored.ratio==0.5f && stored.threshold==1.5f && stored.turn==-4.0f &&
              stored.callCount==3 && stored.nodeCalls[0]==0x64 && stored.nodeCalls[1]==0xB0 &&
              stored.nodeCalls[2]==0x7C,"tracked friction production composition stores and calls");
    }
    {
        io::OldConsole console;
        auto* level = console.*member(LegacyLevel{});
        level->m_unknown18 = true;
        std::string result;
        const auto access = static_cast<AccessType>(2);
        // ELF 0x0843EE44..0x08440024 handles directives before recording.
        check(console.handleCommand("beginRem", result, access) == 2 &&
              level->m_lines1C.empty(), "recording preserves top-level beginRem rejection");
        check(console.handleCommand("REM ignored", result, access) == 1 &&
              level->m_lines1C.empty(), "recording excludes case-insensitive rem");
        result.clear();
        // ELF 0x08440391..0x084403B8 stores the supplied string unchanged;
        // 0x084403C0..0x08440565 counts delimiters before argument parsing.
        check(console.handleCommand("  WhIlE v_x\n", result, access) == 1 &&
              level->m_whileDepth == 1 && level->m_lines1C.back() == "  WhIlE v_x\n",
              "legacy while records raw delimiter");
        check(console.handleCommand("quit", result, access) == 1 && result.empty(),
              "legacy recording swallows body");
        check(console.handleCommand("endWhile ignored", result, access) == 1 && level->m_whileDepth == 0,
              "legacy nested endWhile counts before argument parsing");
        // ELF 0x08440554 -> 0x084406A0 falls through on the outer delimiter.
        // There is no replay handler in OldConsole; normal dispatch rejects it.
        console.handleCommand("endWhile", result, access);
        check(level->m_lines1C.size() == 4 && level->m_lines1C.back() == "endWhile" &&
              level->m_whileDepth == 0 && level->m_unknown18,
              "legacy outer endWhile falls through without replay");
    }
    {
        bool previousValid, valid;
        float previousValue, value;
        normalRandomCache(previousValid, previousValue);
        setNormalRandomCache(true, 0.25f);
        Random random;
        random.m_seed = 17;
        // ELF 0x08166D76..0x08166D9A consumes the cached float without a draw.
        check(random.getNormal() == 0.25f && random.m_seed == 17, "normal cached deviate and seed");
        normalRandomCache(valid, value);
        check(!valid && value == 0.25f, "normal cache reader preserves invalid value");
        setNormalRandomCache(previousValid, previousValue);
    }
    // ELF 0x08372AA0: disabled culling returns before reading the object.
    Vec3 origin = {0, 0, 0};
    check(!collisionCull(false, origin, 0, nullptr, 1), "disabled culler");
    // ELF 0x08166ECE / 0x08372B52: FUCOMI/FUCOMPI with quiet NaN does not raise invalid.
    const auto nan = bf2x87::wide(std::numeric_limits<float>::quiet_NaN());
    std::feclearexcept(FE_ALL_EXCEPT);
    check(!bf2x87::quietGreater(nan, bf2x87::wide(1)) &&
          !bf2x87::quietLess(nan, bf2x87::wide(1)) && !std::fetestexcept(FE_INVALID),
          "quiet unordered comparisons");
    // ELF 0x085258F0/0x08818750/0x084FF670..0x084FF730: absent owners.
    check(!activeCombatArea() && !activeAnimationManager() && !activeAnimation(), "absent authoring cursors");
    check(!inputDevice(static_cast<io::InputDeviceFlags>(0)) &&
          !inputDeviceSetInvertAxis(static_cast<io::InputDeviceFlags>(0), static_cast<io::InputDeviceAxes>(0), true) &&
          !inputDeviceSetAxisScale(static_cast<io::InputDeviceFlags>(0), static_cast<io::InputDeviceAxes>(0), 2),
          "absent input devices");
    auto volatile controlMap = &activeControlMap;
    auto volatile squads = &serverSquadManager;
    (void)controlMap; (void)squads;
    {
        world::EffectBundleTemplate objectTemplate;
        objectTemplate.m_vec318.push_back(17);
        EffectBundleFixture fixture(&objectTemplate);
        // ELF 0x081FB9E0 returns the template vector; 0x081FA110 visits no
        // particle instances when its instance vector is empty.
        check(&fixture.get()->getWorkOnMaterials() == &objectTemplate.m_vec318, "bundle material ownership");
        fixture.speed(Vec3{1, 2, 3}, true, 4);
        fixture.get()->setSpeedForAllEffects();
    }
    // ELF 0x082992E2..0x082993F6 / 0x0829A89B..0x0829A9E9:
    // two reductions per draw; for bounded seeds the 64-bit modular product
    // independently models the instructions without reusing their halves form.
    for (unsigned int seed = 0; seed != 1023; ++seed)
    {
        unsigned int ricochetSteps[4], penetrateSteps[4];
        float ricochetRaw[2], penetrateRaw[2];
        ricochetRandomDraws(seed, ricochetSteps, ricochetRaw);
        penetrateRandomDraws(seed, penetrateSteps, penetrateRaw);
        unsigned long long expected = seed;
        for (int i = 0; i != 4; ++i)
        {
            expected = expected * (i % 2 == 0 ? 24112u : 26143u) % 0x7fffffffu;
            check(ricochetSteps[i] == expected && penetrateSteps[i] == expected,
                  "projectile generator all four reductions");
            if (i % 2 != 0)
            {
                const float raw = static_cast<float>(((expected >> 7) | 1u) + 1u);
                check(ricochetRaw[i / 2] == raw && penetrateRaw[i / 2] == raw,
                      "projectile raw draw floats");
                // ELF 0x082993A3..0x082993E5 and 0x0829A96D..0x0829A98D:
                // exact binary operands; no deviation spill before the vector products.
                // 0.2f = 13421773 / 2^26; the integer numerator fits 48 bits.
                const auto numerator = std::int64_t(13421773) * (8388608 - std::int64_t(raw));
                const bf2x87::Real deviation = bf2x87::Real(numerator) / bf2x87::Real(std::uint64_t(1) << 50);
                check(ricochetRandomDeviationExtended(expected) == deviation &&
                      penetrateRandomDeviationExtended(expected, 0.2f) == deviation,
                      "projectile extended deviation seam");
            }
        }
        const unsigned int first = static_cast<unsigned int>((static_cast<unsigned long long>(seed)
            * 24112u * 26143u) % 0x7fffffffu);
        check(ricochetRandomStep(seed) == static_cast<int>(first) &&
              penetrateRandomStep(seed) == static_cast<int>(first), "projectile generator first draw");
        const unsigned int second = static_cast<unsigned int>((static_cast<unsigned long long>(first)
            * 24112u % 0x7fffffffu) * 26143u % 0x7fffffffu);
        check(ricochetRandomStep(first) == static_cast<int>(second) &&
              penetrateRandomStep(first) == static_cast<int>(second), "projectile generator second draw");
    }
    check(ricochetRandomStep(1) == 0x259287d0 && penetrateRandomStep(1) == 0x259287d0,
          "ELF seed one regression");
    auto* previousAnimations = dice::anim::animationSystemTemplateManager;
    auto* previousEvents = eventManager;
    {
        RandomDistribution distribution;
        distribution.value = 0.7f;
        // ELF 0x08265264..0x0826527F: binary32 0.7 * 30 in extended,
        // truncate, yields 20. The owner seed is replaced on each call.
        FireDelayFixture fixture(17, distribution);
        check(fixture.get()->getFireStartDelayInTicks() == 20 && fixture.randomState() == 3340,
              "fire constant delay and owner seed");
        distribution.distribution = CRD_UNIFORM;
        distribution.variation = 0.7f;
        fixture.inputs(19, distribution);
        check(fixture.get()->getFireStartDelayInTicks() == 20 && fixture.randomState() != 3342,
              "fire uniform extended delay");
        // ELF 0x082653D8..0x082653F9 and 0x08265264..0x08265279:
        // seed 3329 -> raw 0x16781BA1; exact binary operands put the extended
        // sample above 0.7, while a premature float store rounds it below.
        distribution.variation = 0.7000001f; // 0x3F333335; value is 0x3F333333.
        fixture.inputs(6, distribution);
        check(fixture.get()->getFireStartDelayInTicks() == 21, "fire uniform avoids premature sample store");
        distribution.distribution = CRD_NONE;
        distribution.value = -1;
        fixture.inputs(17, distribution);
        check(fixture.get()->getFireStartDelayInTicks() == 0, "fire negative clamp");
    }
    check(dice::anim::animationSystemTemplateManager == previousAnimations &&
          eventManager == previousEvents, "fire fixture teardown restores services");
    {
        const double previousTime = WorldPref::getWorldTime();
        WorldPref::resetWorldTime(1.0);
        RandomDistribution distribution;
        distribution.value = 0.75f;
        ProjectileLifetimeFixture fixture(0.5f, distribution);
        // ELF 0x08284498..0x082844AF: round sampled lifetime + launch,
        // subtract float world time, return ST(0).
        check(fixture.get()->getTimeToLive() == 0.25f, "projectile lifetime fixture");
        // ELF 0x08284608..0x08284632 -> FADDS/FSTPS 0x08284498/9E.
        // Exact binary rational evaluation of those instructions gives 0x3E0EB2AA.
        distribution.distribution = CRD_UNIFORM;
        distribution.value = 0.1f;
        distribution.variation = 0.2f;
        fixture.inputs(0.01f, distribution);
        const unsigned int previousSeed = Rand.m_seed;
        Rand.m_seed = 1;
        WorldPref::resetWorldTime(0);
        check(bits(fixture.get()->getTimeToLive()) == 0x3e0eb2aa, "projectile uniform and launch spill");
        Rand.m_seed = previousSeed;
        world::DefaultRicochetCompTemplate ricochetTemplate;
        auto* ricochet = makeRicochet(&ricochetTemplate, fixture.get());
        float time = 0, damage = 100;
        Vec3 position{};
        // ELF 0x08298E80: zero retained damage fails before touching physics/RNG.
        check(!ricochet->ricochet(Vec3{}, Vec3{0, 0, 10}, Vec3{0, 1, 0},
                                 0, 10, 1, time, position, damage) && damage == 0,
              "ricochet attached fixture refusal");
        destroyRicochet(ricochet);
        world::DefaultPenetrateCompTemplate penetrateTemplate;
        auto* penetrate = makePenetrate(&penetrateTemplate, fixture.get());
        // ELF 0x0829A560: a null target and non-water material refuse before damage.
        check(!penetrate->penetrate(nullptr, Vec3{}, 0, 0, 1, 0, 1, time, position, damage),
              "penetration attached fixture refusal");
        destroyPenetrate(penetrate);
        WorldPref::resetWorldTime(previousTime);
    }
    {
        RandomDistribution distribution;
        distribution.value = 0.75f;
        ParticleLifetimeFixture fixture(distribution);
        // ELF C2 0x08205FC0, TTL store 0x08206136.
        check(fixture.get() && fixture.lifetime() == 0.75f, "particle constructor TTL fixture");
    }
    {
        const unsigned int previousSeed = Rand.m_seed;
        Rand.m_seed = 6;
        RandomDistribution distribution;
        distribution.distribution = CRD_UNIFORM;
        distribution.value = 0.1f;
        distribution.variation = 0.2f;
        ParticleLifetimeFixture fixture(distribution);
        // ELF 0x082071A5 onward -> FSTPS 0x08206136; the instruction
        // operands evaluate to 0x3E3458F3 with no intermediate float stores.
        check(bits(fixture.lifetime()) == 0x3e3458f3, "particle uniform constructor spill");
        Rand.m_seed = previousSeed;
    }
    {
        world::SoldierBasedRecoilCompTemplate objectTemplate;
        world::SoldierBasedRecoilComp object(&objectTemplate);
        // ELF 0x0827CCD0: disabled random force returns before reading game.
        calculateRecoil(object, nullptr, false);
        float pitch, yaw;
        recoilSamples(object, pitch, yaw);
        check(pitch == 0 && yaw == 0, "recoil private body access");
        // ELF C2 0x0825C2B0: a populated table leaves the default Random seed.
        setDeviationTableInitialized(true);
        world::SimpleDeviationCompTemplate deviationTemplate;
        world::DeviationComp* deviation = makeDeviation(&deviationTemplate);
        check(deviationRandomState(deviation) == 0x759dc150u, "deviation subsequent constructor");
        float fields[4];
        world::DeviationCompTemplate* storedTemplate;
        deviationFields(deviation, fields, storedTemplate);
        // ELF 0x0825C2B0: four zero float fields and the borrowed template.
        check(fields[0] == 0 && fields[1] == 0 && fields[2] == 0 && fields[3] == 0 &&
              storedTemplate == &deviationTemplate, "deviation constructor field readers");
        destroyDeviation(deviation);
        setDeviationTableInitialized(false);
        deviation = makeDeviation(&deviationTemplate);
        check(deviationRandomState(deviation) != 0x759dc150u && deviationNormalTable(),
              "deviation first constructor table access");
        destroyDeviation(deviation);
    }
    // ELF 0x08154630/0x08154690: (1-t)*a+t*b, including extrapolation.
    check(lerpFloat(2, 10, 0.25f) == 4 && lerpFloat(2, 10, 2) == 18, "scalar lerp");
    Vec3 a = {2, 4, 6}, b = {10, 12, 14};
    Vec3 v = lerpVec3(a, b, 0.25f);
    check(v.x == 4 && v.y == 6 && v.z == 8, "vector lerp");
    // ELF 0x08154690/0x08154630 retains (1-t), both products and the sum.
    // The original instruction sequence rounds 0.1/0.2/0.3 once to 0x3E051EB9.
    check(bits(lerpFloat(0.1f, 0.2f, 0.3f)) == 0x3e051eb9, "scalar lerp extended precision");
    a = Vec3{0.1f, -0.8f, 0.5f};
    b = Vec3{0.2f, 1.1f, -0.5f};
    v = lerpVec3(a, b, 0.3f);
    check(bits(v.x) == 0x3e051eb9 && bits(v.y) == 0xbe6b851d && bits(v.z) == 0x3e4ccccc,
          "vector lerp extended precision");
    // ELF 0x083D6AC0: only 0, 1 and 2 have named qualities.
    check(std::strcmp(retail_seam::qualityToString(static_cast<SoundQuality>(0)), "High") == 0 &&
          std::strcmp(retail_seam::qualityToString(static_cast<SoundQuality>(1)), "Medium") == 0 &&
          std::strcmp(retail_seam::qualityToString(static_cast<SoundQuality>(2)), "Low") == 0 &&
          std::strcmp(retail_seam::qualityToString(static_cast<SoundQuality>(-1)), "Unknown") == 0,
          "quality names");
    // ELF 0x0840C860: signed arithmetic, without dimension validation.
    check(edgesSize(3, 4) == 23 && edgesSize(0, 0) == 1, "terrain edges");
    // ELF 0x083028E0: empty passes; only ASCII decimal digits pass.
    check(isUint("") && isUint("00123") && !isUint("-1") && !isUint("1a") &&
          !isUint(std::string(1, static_cast<char>(0xff))), "unsigned id spelling");
    // ELF 0x084A6810: mode/size only, zero every timestamp, retain supplied name.
    struct stat status = {};
    status.st_mode = S_IFDIR;
    status.st_size = 123;
    io::FileInfo info;
    info.name = "kept";
    info.creationTimeLow = info.creationTimeHigh = info.lastAccessTimeLow =
        info.lastAccessTimeHigh = info.lastWriteTimeLow = info.lastWriteTimeHigh = 99;
    retail_seam::buildFileInfo(&info, &status);
    check(info.name == "kept" && info.isDirectory && info.size == 123 &&
          !(info.creationTimeLow | info.creationTimeHigh | info.lastAccessTimeLow |
            info.lastAccessTimeHigh | info.lastWriteTimeLow | info.lastWriteTimeHigh), "file info");
    // ELF 0x085B7010/0x085B7020: constants, no argument dereference.
    check(noMobileFlags() == 0x1000000 && noMobilePerformCulling(nullptr), "predicate constants");
    // ELF Base insertions 0x0866DF94/0x0866EC2B and Vehicle 0x0877CEDD
    // belong to separate lists; defaults 0x0866EFB4/0x08783DDB give categories 14/1.
    int baseLists = 0, vehicleLists = 0, baseRespawns = 0;
    for (ConsoleObject* binding : world::objTemplBaseConsoleObjects()) {
        if (std::strcmp(binding->getFunctionName(), "listTemplates") == 0) {
            ++baseLists;
            check(binding->getAccess() == 2 && binding->getCategory() == 14, "Base list metadata");
        }
        if (std::strcmp(binding->getFunctionName(), "respawnDelay") == 0) {
            ++baseRespawns;
            check(binding->getAccess() == 2 && binding->getCategory() == 14, "Base respawn metadata");
        }
    }
    bool sawWingList = false;
    for (ConsoleObject* binding : world::objTemplVehicleConsoleObjects()) {
        if (std::strcmp(binding->getFunctionName(), "listTemplates") == 0) {
            ++vehicleLists;
            sawWingList = true;
            check(binding->getAccess() == 2 && binding->getCategory() == 1, "Vehicle list metadata");
        }
        if (std::strcmp(binding->getFunctionName(), "pitchOffset") == 0)
            check(sawWingList, "Wing list precedes pitchOffset");
    }
    check(baseLists == 1 && vehicleLists == 1 && baseRespawns == 1, "separate console list ownership");
    // ELF 0x080B9600/9750/9800/9910 and deleting variants: borrowed events.
    destroyRadioMessageEW(makeRadioMessageEW(nullptr));
    destroyServerRadioMessageEW(makeServerRadioMessageEW(nullptr));
    destroyStringMessageEW(makeStringMessageEW(nullptr));
    destroyServerStringMessageEW(makeServerStringMessageEW(nullptr));
    EventWrapper* wrappers[] = {makeRadioMessageEW(nullptr), makeServerRadioMessageEW(nullptr),
                               makeStringMessageEW(nullptr), makeServerStringMessageEW(nullptr)};
    destructRadioMessageEW(wrappers[0]);
    destructServerRadioMessageEW(wrappers[1]);
    destructStringMessageEW(wrappers[2]);
    destructServerStringMessageEW(wrappers[3]);
    for (EventWrapper* wrapper : wrappers) ::operator delete(wrapper);
    // ELF 0x08303F00/FC0/FD0/FF0: null/false without reads; 0x08303FE0 returns map address.
    INametagManager* null = makeNullNametagManager();
    check(!nullNametagAddTarget(null, nullptr) && !nullNametagRenderer(null) &&
          !nullOrderMarkertagRenderer(null) && !nullNametagTestAngle(null, nullptr, 1) &&
          null->getItems(), "null nametag tail");
    destroyNullNametagManager(null);
    null = makeNullNametagManager();
    destructNullNametagManager(null);
    ::operator delete(null);
    // ELF 0x081A3B90: null terminates traversal before any access.
    check(!retail_seam::findHelicopterMainEngineObject(nullptr), "empty helicopter tree");
    // ELF 0x08060670/0x08060690: signed word bits and a two-byte cursor step.
    alignas(4) unsigned char bytes[32] = {};
    unsigned char* out = bytes;
    writeRaw(out, static_cast<short>(-1));
    const std::string text("a\0b", 3);
    writeRaw(out, text);
    const unsigned char* in = bytes;
    short word = 0;
    std::string decoded;
    readRaw(in, &word);
    readRaw(in, &decoded);
    check(word == -1 && decoded == text && in == out && bytes[0] == 0xff && bytes[2] == 3,
          "raw word and embedded terminator");
    // ELF 0x0840A100: invalid signed index leaves all fields untouched.
    ai::triple<int, int, int> triple = {1, 2, 3};
    const int element = 9;
    insertInTriple(triple, -1, element);
    check(triple.first == 1 && triple.second == 2 && triple.third == 3, "negative triple index");
    insertInTriple(triple, 1, element);
    check(triple.first == 1 && triple.second == 9 && triple.third == 3, "triple assignment");
    // ELF 0x08162B60/0x08162C00: attribute conversion and pending-error early return.
    Py_NoSiteFlag = 1; // No Python library imports are needed for these built-in objects.
    Py_Initialize();
    PyObject* object = PyModule_New(const_cast<char*>("seam_fields"));
    PyObject* number = PyInt_FromLong(7);
    PyObject_SetAttrString(object, const_cast<char*>("value"), number);
    Py_DECREF(number);
    double real = -1;
    int integer = -1;
    check(extractDoubleField(object, "value", real) && real == 7 &&
          extractIntField(object, "value", integer) && integer == 7, "Python int conversions");
    PyErr_SetString(PyExc_RuntimeError, "pending");
    integer = 123;
    check(!extractIntField(object, "value", integer) && integer == 123 && PyErr_Occurred(),
          "pending Python error");
    PyErr_Clear();
    Py_DECREF(object);
    Py_Finalize();
    // ELF 0x0804F5B0/0x08050710/0x08051210 use the same current-thread primitive.
    check(allocInfoThreadId() == memoryThreadId() && memoryTraceThreadId() == memoryThreadId(),
          "TU thread helpers");
    // Force both sets of symbols into this strict link, including under dead stripping.
    auto volatile engineFrame = &memory::nextVisualFrame;
    auto volatile replayFrame = &memory_image::nextVisualFrame;
    auto volatile engineCallback = &memory::register_err_callback;
    auto volatile replayCallback = &memory_image::register_err_callback;
    check(engineFrame != replayFrame && engineCallback != replayCallback, "independent allocator image hooks");
    // Direct pool access is test-only. Linux retail leaves these inactive at startup.
    if (!memory_image::ChunkPools::isActive()) memory_image::ChunkPools::init();
    memory_image::MemoryPool* oldHead = setChunkPoolFreeHead(32, nullptr);
    check(chunkPoolForSize(32)->m_freeHead == nullptr, "preset free head");
    setChunkPoolFreeHead(32, oldHead);
    // ELF 0x083C5B30/0x083C5B90: little-endian words, unsigned bytes.
    unsigned int words[2] = {0x89abcdef, 0x01234567}, roundtrip[2] = {};
    unsigned char encoded[8];
    md5Encode(encoded, words, 8);
    md5Decode(roundtrip, encoded, 8);
    check(encoded[0] == 0xef && encoded[7] == 1 && roundtrip[0] == words[0] &&
          roundtrip[1] == words[1], "MD5 codecs");

    // Keep all remaining forwarding APIs in this strict link. Their object graphs
    // and full retail cases are supplied by the separate replay target.
    auto volatile attached = &getIsAttached;
    auto volatile children = &ufChildren;
    auto volatile recurse = &ufRecurse;
    auto volatile predicate = &noMobilePredicate;
    auto volatile minimumRadius = &collisionCullMinRadius;
    auto volatile transform = &md5Transform;
    (void)attached; (void)children; (void)recurse; (void)predicate;
    (void)minimumRadius; (void)transform;
    std::printf("retail seam access: %s\n", failures ? "FAIL" : "PASS");
    eventManager=initialEvents;
    return failures ? 1 : 0;
}
#endif
