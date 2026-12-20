// [TEMP] [CHOSEN, not recovered] Independent child processes; manager setup matches object_motion_fixture.
#if !defined(_WIN32)
#include "library_object_state.h"
#include "object_motion_state.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "../../BF2/Game/Objects/AntennaObjectTemplate.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/RemoteControlledObjectTemplate.h"
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "../../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Physics/HeightmapCluster.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
#include "../../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../BF2/Core/EventManager.h"
#include <cstdio>
#include "fixture_blocks.h"
#include <cmath>
#include <sys/wait.h>
#include <unistd.h>
namespace dice { namespace hfe { namespace world {
extern ResponsePhysicsManager* responsePhysicsManager;
extern IBase* heightmapCluster;
} } }
using namespace retail_seam;
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
unsigned checks,failures;
void check(bool ok,const char* name) { ++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",name);} }
struct Logic : CoolingLogicBoundary {
    bool isServer() const override { return true; }
    float getExtraUAVVehicleFlightHeight() const override { return 2; }
};
struct Objects : ObjectManager {
    unsigned rays=0;
    bool intersectLine(IObject*& object,Vec3&,Vec3&,int&,const Vec3&,const Vec3&,ObjectPredicator*,bool,bool,bool,bool,unsigned) override
    { ++rays;object=nullptr;return false; }
};
template<class Base,class Template> struct ReplayObject : Base {
    explicit ReplayObject(const Template* t):Base(t){}
    ~ReplayObject(){this->Object::destroy(false);}
};
struct ControlTemplate : RemoteControlledObjectTemplate {
    ControlTemplate(){uavVehicleSpeed=0;uavVehicleRadius=1;uavVehicleFlightHeight=10;uavVehicleSampleResolution=1;}
};
struct Templates : ObjectTemplateManager {
    ControlTemplate control;
    IObjectTemplate* getTemplate(const std::string& name) const override {
        check(name=="UAVControlObject","081CD47E named control template");return const_cast<ControlTemplate*>(&control);
    }
};
struct Terrain : HeightmapCluster {
    mutable unsigned heights=0,water=0;
    TerrainContactHeight getHeightInWorldCoords(const Vec3&) const override { ++heights;return 7; }
    float getWaterLevelInWorldCoords(const Vec3&) const override { ++water;return 5; }
};
struct Vehicle : ReplayObject<UAVVehicle,UAVVehicleTemplate> {
    explicit Vehicle(const UAVVehicleTemplate* t):ReplayObject(t){}
    Vec3 position{1,2,3};unsigned writes=0;
    const Vec3& getAbsolutePosition() const override { return position; }
    void setAbsolutePosition(const Vec3& p) override { position=p;++writes; }
};
void fixture(unsigned block) {
    PhysicsNodeFixture nodes;
    ResponsePhysicsManager responses;auto* oldResponses=responsePhysicsManager;responsePhysicsManager=&responses;
    EffectBundleTemplate anchorTemplate;EffectBundleFixture anchor(&anchorTemplate);
    EventManager events;auto* oldEvents=eventManager;eventManager=&events;
    ExitGameQuery query;auto* oldGame=game;game=&query;
    Logic logic;auto* oldLogic=gameLogic;gameLogic=&logic;
    Objects objects;auto* oldObjects=objectManager;auto* oldCache=Object::mObjectManager;objectManager=Object::mObjectManager=&objects;
    {
        if(block==0){
            dice::anim::RagDollTemplate t;t.m_skeleton=new dice::anim::Skeleton;
            t.m_skeleton->m_boneCount=4;t.m_skeleton->m_transforms=new Mat4[4];
            for(int i=0;i<4;++i){t.m_skeleton->m_transforms[i]=Mat4::getIdentity();t.m_skeleton->m_transforms[i].m[12]=float(i);t.addParticle(i,1);}
            t.addAngularConstraint(0,1,2,0);
            check(t.m_angularConstraints.size()==1&&t.m_angularConstraints.front().m_distAC==0,"08340AF3..08340B16 angular zero angle");
            t.addAngularConstraint(0,1,2,-180);
            check(t.m_angularConstraints.size()==1&&t.m_angularConstraints.front().m_distAC==-2,"08340B35 signed root and existing constraint update");
            t.addDihedralAngleConstraint(0,1,2,3,180);
            check(t.m_dihedralAngleConstraints.size()==1&&t.m_dihedralAngleConstraints.front().m_targetAD==2,"08340CE3..08340D04 dihedral straight angle");
        }
        if(block==1){
            RopeLinkTemplate lt;auto* link=static_cast<RopeLink*>(lt.createObject());
            RopeParticle start,end;start.m_position={0,0,0};end.m_position={0,2,0};
            auto fields=linkMotionState(*link);fields.start=&start;fields.end=&end;
            GrapplingHookRopeTemplate t;ReplayObject<GrapplingHookRope,GrapplingHookRopeTemplate> rope(&t);
            auto state=ropeMotionState(rope);state.links={link};libraryRopeDirection(rope)={0,0,1};
            check(!rope.checkForEntry(nullptr),"0817A9D4 null player refusal");
            check(libraryRopeAttachAngle(rope,0)==0&&objects.rays==180,"0817B1F0..0817B3EE all no-hit samples and creation yaw");
            state.links.clear();link->Object::destroy(false);link->release();
        }
        if(block==2){
            Templates templates;auto* oldTemplates=objectTemplateManager;objectTemplateManager=&templates;
            {
                Terrain terrain;auto* oldTerrain=heightmapCluster;heightmapCluster=&terrain;
                {
                    UAVVehicleTemplate t;UAVVehicleManager manager;auto* vehicle=new Vehicle(&t);libraryUAV(manager,1)=vehicle;
                    manager.initUAVVehicle(1);
                    check(libraryUAVTeam(*vehicle)==1&&libraryUAVTurnRate(*vehicle)==0&&std::signbit(libraryUAVTurnRate(*vehicle)),"081CD455/081CD551 UAV team and negative-zero bank");
                    check(terrain.heights==5&&terrain.water==1,"081CD576..081CD63F initial height then four samples");
                    check(vehicle->writes==1&&vehicle->position.x==2&&vehicle->position.y==19&&vehicle->position.z==3,"081CD685..081CD6DD stored flight-height sum and final position");
                }
                heightmapCluster=oldTerrain;
            }
            objectTemplateManager=oldTemplates;
        }
        if(block==3){
            AntennaObjectTemplate t;ReplayObject<AntennaObject,AntennaObjectTemplate> antenna(&t);
            libraryAntennaHeading(antenna)=123;antenna.handleVisualUpdate(1,0);
            check(libraryAntennaHeading(antenna)==123,"08168D54 missing skeleton refuses visual update");
        }
    }
    objectManager=oldObjects;Object::mObjectManager=oldCache;gameLogic=oldLogic;game=oldGame;eventManager=oldEvents;responsePhysicsManager=oldResponses;
}
}
int main(int argc,char** argv){
    return retail_seam::runFixtureBlocks(argc,argv,"library object fixture",{
        {"supply",[]{fixture(0);}},{"particle",[]{fixture(1);}},
        {"engine",[]{fixture(2);}},{"antenna",[]{fixture(3);}}},checks,failures);
}
#else
int main(){return 77;}
#endif
