// [TEMP] [CHOSEN, not recovered] Real objects in the existing content-free fixture environment.
#include "object_motion_state.h"
#include "fixture_blocks.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "../../BF2/Game/Objects/GrapplingHookRopeTemplate.h"
#include "../../BF2/Game/Objects/Game/Soldier.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../../BF2/Physics/HeightmapCluster.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
#include "../../BF2/Scene/Object/PlayerManager.h"
#include "../../BF2/Core/EventManager.h"
#include <cerrno>
#include <cfenv>
#include <cstdio>
#include <limits>
#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>
#endif
using namespace dice::hfe;
using namespace dice::hfe::world;
using namespace retail_seam;
namespace dice { namespace hfe { namespace world {
extern IBase* heightmapCluster;
extern ResponsePhysicsManager* responsePhysicsManager;
} } }
namespace {
int checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); } }
struct Logic : CoolingLogicBoundary {
    bool isServer() const override { return true; }
    void removePco(IObject*) override {}
};
struct Players : PlayerManager {
    IPlayer* getPlayerFromId(int) override { return nullptr; }
    IPlayer* getLocalHumanPlayer() override { return nullptr; }
};
struct Objects : ObjectManager {
    int rays=0,removed=0,lod=-1;
    int hitsRemaining=0;
    Vec3 collisionNormal{};
    IObject* collisionObject=nullptr;
    Vec3 firstFrom{},firstDirection{},lastFrom{},lastDirection{};
    bool intersectLine(IObject*& object,Vec3&,Vec3& normal,int&,const Vec3& from,const Vec3& direction,
                       ObjectPredicator*,bool,bool,bool,bool,unsigned) override
    {
        if (!rays) { firstFrom=from; firstDirection=direction; }
        ++rays; lastFrom=from; lastDirection=direction;
        if (hitsRemaining) {
            normal=hitsRemaining==2 ? collisionNormal : Vec3{};
            --hitsRemaining; object=collisionObject; return true;
        }
        object=nullptr; return false;
    }
    void destroyObject(IObject*) override { ++removed; }
    void setOverrideLineTestLod(int value) override { lod=value; }
};
struct Terrain : HeightmapCluster {
    mutable int rays=0;
    mutable Vec3 from{},to{};
    bool intersectRayInWorldCoords(const Vec3& a,const Vec3& b,Vec3&,float&,Vec3&,unsigned char&,bool) const override
    { ++rays; from=a; to=b; return false; }
};
template<class Base,class Template> struct ScopedObject : Base {
    explicit ScopedObject(const Template* t) : Base(t) {}
    ~ScopedObject() { this->Object::destroy(false); }
};
struct Geometry : IBase {
    void addRef() override { unexpectedCallback("geometry addRef"); }
    int getRef() override { unexpectedCallback("geometry getRef"); }
    int release() override { unexpectedCallback("geometry release"); }
    void* queryInterface(unsigned iid) const override
    { check(iid==80007,"08345DC0 colour interface id"); return nullptr; }
};
struct Debug : geom::IDebugRenderer {
    Geometry geometry;
    int queued=0,acquired=0;
    Mat4 transform=Mat4::getIdentity();
    void addRef() override { unexpectedCallback("debug addRef"); }
    int getRef() override { unexpectedCallback("debug getRef"); }
    int release() override { unexpectedCallback("debug release"); }
    void* queryInterface(unsigned) const override { unexpectedCallback("debug query"); }
    void flush() override { unexpectedCallback("debug flush"); }
    void queueGeometry(unsigned id,const Mat4& value,const std::string& technique) override
    { check(id==81016&&technique.empty(),"08345D84 cylinder queue arguments"); ++queued; transform=value; }
    void* acquireGeometry(unsigned id) override
    { check(id==81016&&queued==1,"08345DAE queue precedes acquire"); ++acquired; return &geometry; }
    void clear() override { unexpectedCallback("debug clear"); }
    IBase* createGraph() override { unexpectedCallback("debug graph"); }
    void* destroy(unsigned) override { unexpectedCallback("debug destroy"); }
    void queueFrustum(const Frustum&,unsigned,unsigned char) override { unexpectedCallback("debug frustum"); }
};
}
void fixture(int block)
{
    // Match exit_wind_fixture's construction order and lifetime: managers and anchor
    // precede real objects; all objects die before their borrowed services.
    PhysicsNodeFixture nodes;
    // As in ParticleLifetimeFixture, keep the real response manager installed
    // through object construction and destruction (Zipline sets flag 0x100).
    ResponsePhysicsManager responses;
    auto* oldResponses=responsePhysicsManager; responsePhysicsManager=&responses;
    EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor(&anchorTemplate);
    EventManager events; auto* oldEvents=eventManager; eventManager=&events;
    ExitGameQuery gameQuery; auto* oldGame=game; game=&gameQuery;
    Logic logic; auto* oldLogic=gameLogic; gameLogic=&logic;
    auto* oldTerrain=heightmapCluster;
    Players players; auto* oldPlayers=playerManager; playerManager=&players;
    Objects objects; auto* oldObjects=objectManager; auto* oldCache=Object::mObjectManager;
    objectManager=Object::mObjectManager=&objects;
    {
        // As in exit_wind_fixture, the cluster unsubscribes while this EventManager
        // is still installed. Restore the borrowed globals only after its destructor.
        Terrain terrain; heightmapCluster=&terrain;
        if (block==0) {
            dice::anim::RagDollTemplate t;
            dice::anim::RagDoll n(t); n.m_particles.resize(1);
            auto& p=n.m_particles[0]; p.m_position={2,4,6}; p.m_oldPosition={1,2,3};
            p.m_acceleration={4,8,12}; p.m_lastMove={1,2,3};
            n.verlet(.5f);
            check(p.m_position.x==3.5f&&p.m_position.y==7&&p.m_position.z==10.5f,"08341F93..0834209F Verlet positions");
            check(p.m_lastMove.x==2&&p.m_oldPosition.x==2&&p.m_force.x==0,"083420A2..083420D8 history and clearing");
            p.m_force={2,4,6}; p.m_mass=2; n.m_gravityOverTime=1; n.m_gravityTime=.5f; t.m_gravity=-10;
            n.accumulateForces();
            check(p.m_acceleration.x==1&&p.m_acceleration.y==-3&&p.m_acceleration.z==3,"08342148 force and gravity ramp");
            n.m_isClient=true; p.m_netControlled=true; p.m_position={0,0,0}; p.m_netPosition={4,8,12};
            const float old=exchangeRagDollInterpolation(.25f); n.verlet(.5f); exchangeRagDollInterpolation(old);
            check(p.m_position.x==1&&p.m_position.y==2&&p.m_position.z==3,"08341E94 network interpolation");
            t.m_particleCollisionCriteria1=std::numeric_limits<float>::quiet_NaN(); n.m_hasCollision=true;
            check(!n.getParticleCollision()&&n.m_hasCollision,"08341DB0 unordered collision criterion refuses");
        }
        if (block==1) {
            dice::anim::RagDollTemplate t;
            t.m_skeleton=new dice::anim::Skeleton;
            dice::anim::Skeleton sk; sk.m_boneCount=48; sk.m_transforms=new Mat4[48];
            t.m_skeleton->m_boneCount=48; t.m_skeleton->m_transforms=new Mat4[48];
            for (int i=0;i<48;++i) sk.m_transforms[i]=Mat4::getIdentity();
            sk.m_transforms[0].m[12]=1; sk.m_transforms[0].m[13]=1;
            sk.m_transforms[6].m[12]=2; sk.m_transforms[31].m[12]=2; sk.m_transforms[31].m[14]=2;
            for (int i=0;i<48;++i) t.m_skeleton->m_transforms[i]=sk.m_transforms[i];
            t.addParticle(1,1); t.addParticle(6,1); t.addParticle(31,1);
            check(t.getBoneDistance(1,6)==2,"0834066F reference-bone distance");
            check(t.getBoneDistance(-1,6)==2,"083406D0 identity fallback");
            auto* n=t.makeInstance(Mat4::getIdentity(),{0,0,0},sk);
            check(n->m_particles[1].m_position.x==2&&n->m_particles[1].m_oldPosition.x==2,"083400FE..08340156 make/reset registration");
            t.toSkeleton(0,1,6); n->applyOnSkeleton();
            check(sk.m_transforms[0].m[12]==-0.58578646f,"08348305 live bone-distance translation");
            n->applyOnSkeleton();
            check(sk.m_transforms[0].m[12]==-0.58578646f,"083487AC local-coordinate scratch cleared");
            delete n;
        }
        if (block==2) {
            Debug renderer; ragDollDebugSegment({0,0,0},{2,0,0},&renderer);
            check(renderer.queued==1&&renderer.acquired==1&&renderer.transform.m[12]==1,"08345BE9 midpoint and renderer callbacks");
        }
        if (block==3) {
            ZiplineTemplate t; ScopedObject<Zipline,ZiplineTemplate> line(&t);
            ziplineTimeout(line)=std::numeric_limits<float>::quiet_NaN(); ziplineRiderCount(line)=1;
            line.updateTimeOut(.1f);
            check(ziplineTimeout(line)==0&&objects.removed==0,"081D0F14 unordered timeout counts with rider");
            check(!line.wireBoxCheckForCollision({1,2,3},.3f,1.5f)&&objects.rays==54,"081CFBF0 wire probe count");
            // ELF 081CFBF0..081CFC34: the first basis is {1,0,0}; add its
            // radius-scaled X to position.x before passing the upward ray.
            check(objects.firstFrom.x==1.3f&&objects.firstDirection.y==1.5f&&objects.lastFrom.y==3.5f,"081CFCC9 wire ray origins");
        }
        if (block==4) {
            ZiplineTemplate t; Vec3 end{9,9,9}; Mat4 m=Mat4::getIdentity();
            check(!t.checkForRopeCreation(nullptr,m,{0,0,0},end,false,nullptr)&&objects.rays==1&&terrain.rays==1,"081D18E1/081D19C3 coarse object then terrain");
            objects.rays=terrain.rays=0;
            check(!t.findRopeCollisionPoint(nullptr,{0,0,0},{3,4,0},end,false,nullptr)&&objects.rays==2&&terrain.rays==1&&objects.lod==-1,"081D1BB8/081D1CF0 placement probes and LOD restore");
            // ELF 081D1EB7 saves 3/5 as binary32 before 081D1AF7 multiplies by 50.
            check(end.x==9&&objects.lastDirection.x==30.0000019073486328125f&&objects.lastDirection.y==40,"081D1AD0 normalized search radius; refusal retains output");
        }
        if (block==5) {
            ZiplineContainerTemplate t; ScopedObject<ZiplineContainer,ZiplineContainerTemplate> n(&t);
            check(!n.CheckTerrainCollision(nullptr)&&terrain.rays==1,"081D44DF terrain no-hit callback");
            check(!n.CheckObjectCollision(nullptr)&&objects.rays==4,"081D3E37..081D422E all no-hit object rays");
            n.updateZiplineAnimation(.1f);
            check(ziplineMotionState(n).motion.x==0,"081D45A7 detached animation leaves motion");
        }
        if (block==6) {
            GrapplingHookRopeTemplate t; ScopedObject<GrapplingHookRope,GrapplingHookRopeTemplate> n(&t);
            auto s=ropeMotionState(n); s.owner=-1; s.particles.resize(2); s.timeAwake=0;
            s.unused=0; s.riders=0; s.cooldown=1; s.hooked=true; s.hookedTime=1; s.hookedLimit=1;
            ropeTimers(n,std::numeric_limits<float>::epsilon()/4);
            check(!s.awake&&s.pending,"08179F39 compares live hooked timer before rounding");
            check(!ropeWireBox(n,{0,0,0},.3f,1.5f)&&objects.rays==54,"0817C9C0 rope wire probe count");
            ropeClimbable(n);
        }
        if (block==7) {
            RopeLinkTemplate lt; auto* link=static_cast<RopeLink*>(lt.createObject());
            RopeParticle start,end; start.m_position={0,0,0}; end.m_position={0,2,0};
            auto fields=linkMotionState(*link); fields.start=&start; fields.end=&end;
            link->setTransformation();
            check(link->getAbsolutePosition().y==1.05f,"081A5387/081A5406 link midpoint then lift");
            GrapplingHookRopeTemplate t; ScopedObject<GrapplingHookRope,GrapplingHookRopeTemplate> n(&t);
            auto s=ropeMotionState(n); s.links={link,link}; ropeLinkCollision(n);
            ropeClimbable(n); check(fields.direction==1,"0817A84B normalized climb classification");
            s.links={link,link,link}; s.restSquared=1; ropeConstraints(n);
            // ELF 081788D6 / 08178953 / 08178961 / 0817896E: saved .6f,
            // live (2-.7f) weight, saved product, then endpoint subtraction.
            check(start.m_position.y==.42f&&end.m_position.y==1.22f,"08178870 asymmetric constraint correction and end reload");
            std::fenv_t environment; std::fegetenv(&environment);
            std::fesetround(FE_DOWNWARD);
            start.m_position=start.m_previousPosition={0,0,0};
            end.m_position=end.m_previousPosition={0,2,0};
            s.hooked=true; objects.hitsRemaining=2; objects.rays=0;
            objects.collisionObject=link;
            objects.collisionNormal={0.999999940395355224609375f,
                0.0004734859685413539409637451171875f,
                0.0001192879353766329586505889892578125f};
            ropeLinkCollision(n);
            std::fesetenv(&environment);
            // ELF 0817990E stores squaredLength-1, not 1-squaredLength. Under
            // downward rounding only the former is strictly below FLT_EPSILON;
            // the normal stays unchanged. The downward-rounded X offset at
            // 08179A5B/08179AB5 is the binary32 predecessor of .0001f.
            const float offset=0.000099999990197829902172088623046875f;
            check(objects.rays==4&&start.m_position.x==offset&&end.m_position.x==offset,
                  "0817990E downward near-unit subtraction keeps the normal");
            s.links.clear(); link->Object::destroy(false); link->release();
        }
        if (block==8) {
            LadderContainerTemplate lt; ScopedObject<LadderContainer,LadderContainerTemplate> ladder(&lt);
            ladder.handleUpdate(.1f,0);
            check(!ladderMotionState(ladder).ladder,"0818B6BB detached ladder returns");
            DropVehicleTemplate dt; ScopedObject<DropVehicle,DropVehicleTemplate> drop(&dt);
            dropMotionState(drop).vehicle=nullptr; drop.handleUpdate(.1f,0);
            check(objects.removed==1&&!dropMotionState(drop).vehicle,"08176E80 missing vehicle removes controller");
            GrapplingHookRopeContainerTemplate rt;
            ScopedObject<GrapplingHookRopeContainer,GrapplingHookRopeContainerTemplate> container(&rt);
            ropeClimbAnimation(container);
            check(ropeContainerMotionState(container).state==GrapplingHookRopeContainer::AnimationState_4,"0817EB82 no animation system returns");
        }
    }
    objectManager=oldObjects; Object::mObjectManager=oldCache;
    playerManager=oldPlayers; heightmapCluster=oldTerrain; gameLogic=oldLogic;
    game=oldGame; eventManager=oldEvents;
    responsePhysicsManager=oldResponses;
}
int main(int argc,char** argv)
{
#if !defined(_WIN32)
    return retail_seam::runFixtureBlocks(argc,argv,"object motion fixture",{
#define BLOCK(index) {#index,[]{fixture(index);}}
        BLOCK(0),BLOCK(1),BLOCK(2),BLOCK(3),BLOCK(4),BLOCK(5),BLOCK(6),BLOCK(7),BLOCK(8)
#undef BLOCK
    },checks,failures);
#else
    for (int block=0;block<9;++block) {
        fixture(block);
    }
    std::printf("object motion fixture: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
#endif
}
