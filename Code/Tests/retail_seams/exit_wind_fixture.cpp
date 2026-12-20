// [TEMP] [CHOSEN, not recovered] Real-object arithmetic and callback ordering; no startup or sockets.
#include "exit_state.h"
#include "fixture_blocks.h"
#include "wind_affector_state.h"
#include "container_input_state.h"
#include "mission_state.h"
#include "ragdoll_constraint_state.h"
#include "exit_game_query.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "callback_boundaries.h"
#include "traversal_state.h"
#include "template_geometry_state.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/PlayerControlObjectTemplate.h"
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "../../BF2/Animation/BoneAnimation/AnimationSystem.h"
#include "../../BF2/Physics/HeightmapCluster.h"
#include "../../BF2/Core/EventManager.h"
#include "../../BF2/Scene/Object/WindManager.h"
#include "../../BF2/IO/Input/PlayerInput.h"
#include <limits>
#include <string>
#if !defined(_WIN32)
#include <cerrno>
#include <sys/wait.h>
#include <unistd.h>
#endif
using namespace dice::hfe;
using namespace dice::hfe::world;
using namespace retail_seam;
namespace dice { namespace hfe { namespace world { extern IBase* heightmapCluster; } } }
namespace {
int checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); } }
struct Chute : Parachute {
    Vec3 position{2,8,3};
    explicit Chute(const ParachuteTemplate* t) : Parachute(t) {}
    const Vec3& getAbsolutePosition() const override { return position; }
    ~Chute() { exitAnimationSystem(*this)=nullptr; Object::destroy(false); }
};
struct Control : PlayerControlObject {
    Mat4 transform=Mat4::getIdentity();
    explicit Control(const PlayerControlObjectTemplate* t) : PlayerControlObject(t) {}
    const Mat4& getAbsoluteTransformation() const override { return transform; }
    ~Control() { Object::destroy(false); }
};
struct Terrain : HeightmapCluster {
    bf2x87::Real height=bf2x87::wide(0);
    mutable int calls=0;
    float water=0;
    mutable Vec3 rayStart{},rayEnd{};
    mutable int rays=0;
    TerrainContactHeight getHeightInWorldCoords(float x,float z) const override
    { ++calls; check(x==2&&z==3,"08195575 terrain coordinates"); return height; }
    bool intersectRayInWorldCoords(const Vec3& from,const Vec3& to,Vec3&,float&,Vec3&,unsigned char&,bool twoSided) const override
    { ++rays; rayStart=from; rayEnd=to; check(twoSided,"083437A3 terrain ray flag"); return false; }
    float getWaterLevelInWorldCoords(const Vec3&) const override { return water; }
};
struct Animation : dice::anim::IAnimationSystem {
    std::string* calls;
    Chute* chute=nullptr;
    Animation* replacement=nullptr;
    explicit Animation(std::string& s) : calls(&s) {}
    [[noreturn]] static void unexpected() { std::fputs("[FRONTIER] exit animation observer unexpected call\n",stderr); std::fflush(stderr); std::abort(); }
    dice::anim::AnimationSystemTemplate* getTemplate() override { unexpected(); }
    void reset() override { unexpected(); }
    void update(IObject*,float) override { unexpected(); }
    void applyOnSkeleton(dice::anim::Skeleton*,bool) override { unexpected(); }
    void disable(bool) override { unexpected(); }
    bool playTrigger(const std::string&,bool) override { unexpected(); }
    bool playPostTrigger(const std::string&,bool) override { unexpected(); }
    void setActiveTrigger(const std::string&,bool) override { unexpected(); }
    void copyStateToSystem(IAnimationSystem*,bool) override { unexpected(); }
    void setTriggerPose(unsigned int) override { unexpected(); }
    void setTriggerMessage(unsigned int v) override { *calls+='s'; *calls+=char('0'+v); }
    void setTriggerOnceMessage(unsigned int) override { unexpected(); }
    void clearTriggerMessage(unsigned int v) override
    {
        *calls+=char('0'+v);
        if (replacement) { exitAnimationSystem(*chute)=replacement; replacement=nullptr; }
    }
    void setTriggerMovement(float,const Vec3&,float,const Vec3&) override { unexpected(); }
    void getPlayingAnimationLength(float&,float&,bool) override { unexpected(); }
    void syncMovementAnimations(const IAnimationSystem*) override { unexpected(); }
    void setForceTime(float) override { unexpected(); }
    float getForceTime() override { unexpected(); }
};
struct WindObject : Object {
    Mat4 transform=Mat4::getIdentity();
    Vec3 position{0,0,0};
    mutable std::string calls;
    explicit WindObject(const IObjectTemplate* t) : Object(t) {}
    const Mat4& getAbsoluteTransformation() const override { calls+='t'; return transform; }
    const Vec3& getAbsolutePosition() const override { calls+='p'; return position; }
    ~WindObject() { Object::destroy(false); }
};
struct MissionHost : WindObject {
    mutable int queries=0;
    int applications=0;
    explicit MissionHost(const IObjectTemplate* t) : WindObject(t) {}
    const Mat4& getRelativeTransformation() const override { ++queries; return transform; }
    void setRelativeTransformation(const Mat4& value) override { ++applications; transform=value; }
};
struct Mission : TurnableRemoteControlledObject {
    explicit Mission(const TurnableRemoteControlledObjectTemplate* t) : TurnableRemoteControlledObject(t) {}
    ~Mission() { Object::destroy(false); }
};
struct LineContainer : ZiplineContainer {
    explicit LineContainer(const ZiplineContainerTemplate* t) : ZiplineContainer(t) {}
    ~LineContainer() { Object::destroy(false); }
};
struct ClimbContainer : LadderContainer {
    explicit ClimbContainer(const LadderContainerTemplate* t) : LadderContainer(t) {}
    ~ClimbContainer() { Object::destroy(false); }
};
struct Logic : CoolingLogicBoundary {
    int removals=0;
    void removePco(IObject*) override { ++removals; }
};
}
// Each case owns the same node manager and object-manager/culler fixture used by
// soldier_fixture.cpp, plus its event manager, game query and PCO-removal observer.
// Objects leave scope before their services; templates outlive their instances.
void fixture(int block)
{
    PhysicsNodeFixture physicsEnvironment;
    EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor(&anchorTemplate);
    EventManager events;
    EventManager* previousEvents=eventManager; eventManager=&events;
    IGame* previousGame=game; ExitGameQuery query; game=&query;
    IGameLogic* previousLogic=gameLogic; Logic logic; gameLogic=&logic;
    IBase* previousTerrain=heightmapCluster;
    IBase* previousWind=windManager; windManager=nullptr;
    {
        Terrain terrain; heightmapCluster=&terrain;
        if (block==0) {
        ParachuteTemplate chuteTemplate;
        Chute chute(&chuteTemplate);
        std::string firstCalls,secondCalls;
        Animation first(firstCalls),second(secondCalls);
        first.chute=&chute; first.replacement=&second;
        exitAnimationSystem(chute)=&first;
        setParachuteTriggerState(chute,{-1,7,6});
        terrain.height=bf2x87::wide(0.000000000931322574615478515625f);
        updateParachuteTrigger(chute);
        auto state=parachuteTriggerState(chute);
        check(state.trigger==2&&state.previous==7,"081955A8 live clearance selects closed trigger");
        check(firstCalls=="1"&&secondCalls=="24s2","0819543B..081954AD reload system after callbacks");
        check(terrain.calls==1,"08195575 one terrain query");
        terrain.height=bf2x87::wide(std::numeric_limits<float>::quiet_NaN());
        updateParachuteTrigger(chute);
        check(parachuteTriggerState(chute).trigger==1,"08195598 unordered clearance selects open trigger");
        setParachuteTriggerState(chute,{1,1,2}); updateParachuteTrigger(chute);
        check(parachuteTriggerState(chute).trigger==4,"0819558B positive countdown selects collapse");
        exitAnimationSystem(chute)=nullptr;
        PlayerControlObjectTemplate controlTemplate;
        setExitTemplate(controlTemplate,false,false,{1,2,3});
        Control control(&controlTemplate);
        control.transform.m[0]=16777216; control.transform.m[4]=0.5f; control.transform.m[8]=-5592405.5f;
        check(control.isAllowedToExit(),"08198F99 unrestricted exit succeeds");
        check(exitAlternatePosition(control).x==0.5f,"08198F8B affine products remain live");
        setExitTemplate(controlTemplate,true,false,{1,2,3});
        check(!control.isAllowedToExit(),"08198989 explicit exit refusal");
        }
        if (block==1) {
        WindAffectorTemplate windTemplate;
        WindAffector wind(&windTemplate);
        WindObject windObject(&anchorTemplate); wind.setObject(&windObject);
        windTemplate.setWindDirection({0,1,0}); windTemplate.setWindSpeed(8); windTemplate.setWindFalloff(2);
        Vec3 direction{9,9,9}; float speed=-1;
        wind.getAbsoluteWindDirectionAndSpeed({1,0,0},direction,speed);
        check(speed==6&&direction.y==1&&windObject.calls=="tp","082B4320 directional calls and attenuation");
        windObject.calls.clear(); windTemplate.setWindType("Point");
        wind.getAbsoluteWindDirectionAndSpeed({1,0,0},direction,speed);
        check(speed==6&&direction.x==1&&windObject.calls=="pp","082B4453 point repeats position query");
        windObject.calls.clear(); windTemplate.setWindType("RadialDir"); windTemplate.setWindRadialFalloff(2);
        wind.getAbsoluteWindDirectionAndSpeed({1,0,0},direction,speed);
        check(speed==8&&direction.x==0.45f&&direction.y==0.55f&&windObject.calls=="tp","082B402B radial blend");
        windBlowTime(wind)=1; wind.update(2);
        check(!wind.getIsActive()&&windBlowTime(wind)==-1,"082B3EE2 expired wind disables");
        }
        if (block==2) {
        ZiplineContainerTemplate lineTemplate;
        {
        LineContainer line(&lineTemplate);
        setZiplineInputState(line,{0,-1,0,29});
        line.addForce(2);
        check(ziplineInputState(line).force==30,"081D6D13 real force clamp");
        io::PlayerInput input{};
        input.mappingFlags=(1ULL<<io::PIThrottle)|(1ULL<<io::PIUse);
        input.inputs[io::PIThrottle]=std::numeric_limits<float>::quiet_NaN();
        input.inputs[io::PIUse]=1;
        line.handlePlayerInput(nullptr,input,0,0);
        check(ziplineInputState(line).use==-1&&std::isnan(ziplineInputState(line).throttle),"081D3329 held-use sentinel and unordered throttle");
        input.inputs[io::PIUse]=0; line.handlePlayerInput(nullptr,input,0,0);
        check(ziplineInputState(line).use==0,"081D3331 released-use latch");
        }
        check(logic.removals==1,"ZiplineContainer destructor removes the unparented PCO");
        }
        if (block==3) {
        LadderContainerTemplate ladderTemplate;
        ClimbContainer ladder(&ladderTemplate);
        ladderInputForce(ladder)=std::numeric_limits<float>::quiet_NaN(); ladder.addForce(1);
        check(std::isnan(ladderInputForce(ladder)),"0818D08F real unordered force");
        }
        if (block==4) {
        TurnableRemoteControlledObjectTemplate missionTemplate;
        setMissionTemplate(missionTemplate,4,1);
        Mission mission(&missionTemplate);
        MissionHost host(&anchorTemplate);
        setRemoteHost(mission,&host,{0,0,0});
        Vec3 target{1,0,0}; mission.initMission(target);
        const auto initial=missionState(mission);
        check(initial.status==1&&initial.sign==1&&initial.rotationAxis==0&&initial.fixedAxis==2,"081CB34B mission initialization");
        host.queries=0;
        check(mission.updateMission(0.01f)==1&&host.queries==2&&host.applications==1,"081CB8DA reloads host transformation before multiply");
        auto missionSnapshot=missionState(mission);
        missionSnapshot.previousAngle=std::numeric_limits<float>::quiet_NaN();
        missionSnapshot.targetAngle=0;
        setMissionState(mission,missionSnapshot);
        check(mission.updateMission(0)==2,"081CB728 unordered previous angle reaches target test");
        }
        if (block==17) {
            // These templates own their ordinary fields only; the surrounding
            // known fixture environment owns the object manager and cullers.
            LadderTemplate simple;
            const float nan=std::numeric_limits<float>::quiet_NaN();
            setTreeDiameter(simple,nan);
            check(std::isnan(simple.getTreeCollisionDiameter()),"081F2BF3 unordered tree diameter preserved");
            setTreeDiameter(simple,-1);
            check(simple.getTreeCollisionDiameter()==0,"081F2BF3 negative tree diameter clamps");
            AreaObjectTemplate area;
            area.m_triggerRadius=1;
            addAreaLinePoint(area,{-1,2});
            check(area.m_linePoints.size()==1&&area.m_areaBounds.m_min.x==-3&&area.m_areaBounds.m_max.z==4,
                  "0816B3B9..0816B3F6 area point bounds");
        }
        if (block>=5&&block<=16) {
        dice::anim::RagDollTemplate ragTemplate;
        ragTemplate.m_particleIndexes[9]=0; ragTemplate.m_particleIndexes[4]=1; ragTemplate.m_particleIndexes[47]=2;
        ragTemplate.m_particleCollisionCriteria2=0.25f;
        dice::anim::RagDoll rag(ragTemplate); rag.m_particles.resize(4);
        if (block==5) {
        rag.m_particles[0].m_position={9,std::numeric_limits<float>::quiet_NaN(),0};
        rag.m_particles[1].m_position={4,0,0}; rag.m_particles[2].m_position={47,-1,0};
        check(ragDollLowestPosition(rag).x==9,"08348A1D unordered head comparison retains selected foot");
        check(rag.m_collisionTimer==0.5f,"0834176C constructor collision timer");
        rag.m_particles[0].m_position={1,2,3}; rag.m_particles[0].m_oldPosition={0.5f,1,1.5f};
        check(rag.getParticleSpeed(9).z==1.5f,"08341D8A particle speed subtraction");
        }
        if (block==6) {
        rag.m_particles[0].m_position={0,0,0}; rag.m_particles[1].m_position={10,0,0};
        ragTemplate.m_distanceConstraints.push_back({0,1,6});
        rag.checkDistanceConstraints();
        check(rag.m_particles[0].m_position.x==2&&rag.m_particles[1].m_position.x==8,"08343C63 distance constraint positions");
        }
        if (block==7) {
        rag.m_particles[0].m_position={2,0,0}; rag.m_particles[1].m_position={8,0,0};
        ragTemplate.m_distanceLessThanConstraints.push_back({0,1,10});
        rag.checkDistanceLessThanConstraints();
        check(rag.m_particles[0].m_position.x==0&&rag.m_particles[1].m_position.x==10,"08343E8B minimum-distance constraint positions");
        }
        if (block==8) {
        rag.m_particles[0].m_position={0,0,0};
        rag.m_particles[1].m_position={5,0,0}; rag.m_particles[2].m_position={10,0,0};
        ragTemplate.m_angularConstraints.push_back({0,1,2,3,3,6});
        rag.checkAngularConstraints();
        check(rag.m_particles[0].m_position.x==0&&rag.m_particles[1].m_position.x==5&&rag.m_particles[2].m_position.x==10,"083444E3..08344511 positive target is a minimum");
        ragTemplate.m_angularConstraints.front().m_distAC=-6;
        rag.checkAngularConstraints();
        check(rag.m_particles[0].m_position.x==2&&rag.m_particles[1].m_position.x==5&&rag.m_particles[2].m_position.x==8,"08344586 angular endpoint correction and adjacent lengths");
        }
        if (block==9) {
        for (int i=0;i<4;++i) rag.m_particles[i].m_position={float(i*2),0,0};
        ragTemplate.m_dihedralAngleConstraints.push_back({0,1,2,3,2,2,2,8});
        rag.checkDihedralAngleConstraints();
        check(rag.m_particles[0].m_position.x==-1&&rag.m_particles[1].m_position.x==2&&rag.m_particles[2].m_position.x==4&&rag.m_particles[3].m_position.x==7,"083450C8..083455E7 nested dihedral distances");
        }
        if (block==10) {
        rag.m_hasCollision=false; rag.m_collisionTimer=1;
        ragTemplate.m_particleCollisionCriteria1=0;
        rag.m_particles[0].m_lastMove={0,-2,0};
        rag.addHitImpact(rag.m_particles[0],{0,1,0},7);
        check(rag.m_hasCollision&&rag.m_particleCollision.m_strength==2&&rag.m_particleCollision.m_material==7,"08342238 accepted impact store");
        }
        if (block==11) {
        const auto collisionSettings=exchangeRagDollCollisionSettings({0,0,1});
        rag.m_updateMode=2; rag.m_isClient=false; rag.m_particles.resize(1);
        rag.m_particles[0].m_position={0,2,0}; rag.m_particles[0].m_oldPosition={0,2,0};
        rag.m_particles[0].m_size=2;
        terrain.water=0; terrain.rays=0;
        rag.checkCollisionConstraints();
        check(terrain.rays==1&&terrain.rayStart.y==3&&terrain.rayEnd.y==0,"083437E8 terrain ray uses stored start and extended endpoint");
        terrain.water=std::numeric_limits<float>::quiet_NaN();
        rag.checkCollisionConstraints();
        check(rag.m_particles[0].m_position.y==2,"0834387E unordered water level refuses drift");
        exchangeRagDollCollisionSettings(collisionSettings);
        }
        if (block==12) {
            const int bones[]={1,2,4,6,7,9,31};
            rag.m_particles.resize(7);
            for (int i=0;i<7;++i) ragTemplate.m_particleIndexes[bones[i]]=i;
            rag.m_particles[0].m_position={1,0,0};
            rag.m_particles[1].m_position={1,-1,0};
            rag.m_particles[2].m_position={1,-2,0};
            rag.m_particles[3].m_position={-1,0,0};
            rag.m_particles[4].m_position={-1,-1,0};
            rag.m_particles[5].m_position={-1,-2,0};
            rag.m_particles[6].m_position={0,1,0};
            rag.checkLegAngularConstraints();
            // ELF 08344CC0..08344D64: side=(0,0,-1), dot=0,
            // correction=(0.5-0)*0.01; knee adds and ankle subtracts.
            check(rag.m_particles[1].m_position.z==-0.005f&&rag.m_particles[2].m_position.z==0.005f&&
                  rag.m_particles[4].m_position.z==-0.005f&&rag.m_particles[5].m_position.z==0.005f,
                  "08344D14..08344D64 both leg endpoint stores");
        }
        if (block==13) {
            ragTemplate.m_particleIndexes[2]=0; ragTemplate.m_particleIndexes[4]=1;
            ragTemplate.m_particleIndexes[7]=2; ragTemplate.m_particleIndexes[9]=3;
            rag.m_particles[0].m_position={0,0,0}; rag.m_particles[1].m_position={0,1,0};
            rag.m_particles[2].m_position={10,0,0}; rag.m_particles[3].m_position={10,1,0};
            rag.checkCapsuleConstraints();
            check(rag.m_particles[0].m_position.x==0&&rag.m_particles[3].m_position.x==10,
                  "0834234F separated capsules skip correction");
        }
        if (block==14) {
            dice::anim::RagDoll::restoreCollidingObjects();
            rag.checkCollisionCapsulesAgainstObjects();
            check(rag.m_particles[0].m_position.x==0,"0834284D empty object list leaves capsules untouched");
        }
        if (block==15) {
            for (int i=0;i<4;++i) rag.m_particles[i].m_position={float(i*2),0,0};
            ragTemplate.m_dihedralAngleConstraints.push_back({0,1,2,3,2,2,2,8});
            rag.m_isClient=true; rag.m_particles[2].m_netControlled=true;
            rag.checkDihedralAngleConstraints();
            check(rag.m_particles[3].m_position.x==6,"083450E4..083450EE C network flag gates initial D correction");
        }
        if (block==16) {
            ragTemplate.m_particleIndexes[1]=0; ragTemplate.m_particleIndexes[6]=1; ragTemplate.m_particleIndexes[31]=2;
            rag.m_particles[0].m_position={1,0,0}; rag.m_particles[1].m_position={-1,0,0};
            rag.m_particles[2].m_position={0,1,0};
            const Vec3 right=rag.getRight(),forward=rag.getForward(),up=rag.getUp();
            check(right.x==1&&right.y==0&&right.z==0,"083460D3..083461AA hip difference axis");
            check(forward.x==0&&forward.y==0&&forward.z==-1,"08345F30..08346044 shoulder cross axis");
            check(up.x==0&&up.y==1&&up.z==0,"083461DF..083462CA right cross forward axis");
        }
        }
    }
    windManager=previousWind; heightmapCluster=previousTerrain; gameLogic=previousLogic;
    game=previousGame; eventManager=previousEvents;
}
int main(int argc,char** argv)
{
#if !defined(_WIN32)
    return retail_seam::runFixtureBlocks(argc,argv,"exit and wind fixture",{
#define BLOCK(index) {#index,[]{fixture(index);}}
        BLOCK(0),BLOCK(1),BLOCK(2),BLOCK(3),BLOCK(4),BLOCK(5),BLOCK(6),BLOCK(7),BLOCK(8),
        BLOCK(9),BLOCK(10),BLOCK(11),BLOCK(12),BLOCK(13),BLOCK(14),BLOCK(15),BLOCK(16),BLOCK(17)
#undef BLOCK
    },checks,failures);
#else
    for (int block=0;block<18;++block) {
        fixture(block);
    }
    std::printf("exit and wind fixture: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
#endif
}
