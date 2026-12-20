// [TEMP] [CHOSEN, not recovered] Real AI classes with the navigation fixture's registry setup.
#include "replay.h"
#include "../ai_numeric_equal.h"
#include "strategic_fixture.h"
#include "plane_fixture.h"
#include "squad_fixture.h"
#include "call_site_oracle.h"
#include "../../BF2/AI/AIDLL/AI/AIStrategic/SAI.h"
#include "../../BF2/AI/AIDLL/AI/Main/BotBehaviourManager.h"
#include "../../BF2/AI/AIDLL/AI/AIStrategicEntity/AIStrategicObjectManager.h"
#include "../../BF2/AI/AIDLL/AI/AIPathFinding/NavMesh/QuadTree.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/SquadCoordinator.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/HeliControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/TankControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/InfanteryControl.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPATurnTowardsDirection.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalKnown.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIMobileReal.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/SensingAgent.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/WPCloseTo.h"
#include "../../BF2/AI/AIDLL/AI/AIStrategicEntity/AIStrategicObject.h"
#include "../../BF2/Platform/X87Compat.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPAAimAtObject3d.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMain.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotNavigation.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMemory.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotSubObjects.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/InformationReal.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/InformationKnown.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/WeaponInfoKnown.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/SCurve.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/NavMeshArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPALookInDir.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPConTrue.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPConFalse.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPARunOverObject.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPWrapperAiming.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPWrapperLookAt.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPAAimAtPoint.h"
#include "../../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../BF2/AI/AIDLL/AI/Main/InformationManager.h"
#include "../../BF2/AI/AIDLL/AI/Main/AISettings.h"
#include "../../BF2/AI/AIDLL/AI/Main/AIRandom.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/AI/AIInterface/Module/BFConsole.h"
#include "../../BF2/IO/Input/PlayerInput.h"
#include "../retail_seams/member_access.h"
#include <cerrno>
#include <cfenv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <type_traits>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::ai;
#include "gts_fixture.h"
#include "gts_instructions.h"
#include "bridge_instructions.h"
#include "curve_instructions.h"
#include "weapon_fixture.h"
namespace r=retail_seam::ai_tick;
namespace retail_seam { namespace access {
RETAIL_MEMBER(Equipment,BotMain,unsigned int,m_currentEquipment)
RETAIL_MEMBER(FiringTarget,BotMain,unsigned int,m_firingTarget)
RETAIL_MEMBER(FiringTime,BotMain,double,m_firingTargetTime)
RETAIL_MEMBER(RepairDeadline,SquadCoordinator,double,m_d188)
RETAIL_MEMBER(MissionPosition,SquadCoordinator,Vec3,m_v28)
RETAIL_MEMBER(MissionType,SquadCoordinator,int,m_i40)
RETAIL_MEMBER(SquadMembers,SquadCoordinator,std::vector<SquadMember*>,m_squadMembers)
RETAIL_MEMBER(SquadLeader,SquadCoordinator,int,m_squadLeaderIndex)
RETAIL_MEMBER(TreePolygons,QuadTree,Polygon*,m_polygons)
RETAIL_MEMBER(TreeVertices,QuadTree,Vec3*,m_vertices)
RETAIL_MEMBER(TreeIndices,QuadTree,unsigned int*,m_vertexIndices)
RETAIL_MEMBER(TreePolygonCount,QuadTree,unsigned int,m_numberOfPolygons)
RETAIL_MEMBER(TreeVertexCount,QuadTree,unsigned int,m_vertexCount)
RETAIL_MEMBER(TreeIndexCount,QuadTree,unsigned int,m_vertexIndexCount)
RETAIL_MEMBER(TreeLeafLimit,QuadTree,int,m_minPolygonsInLeaf)
RETAIL_MEMBER(TreeDepthLimit,QuadTree,int,m_maxDepthInTree)
RETAIL_MEMBER(TreeBuildDepth,QuadTree,int,m_gtsBuildValue)
RETAIL_MEMBER(TreeNodeCount,QuadTree,unsigned int,m_numberOfNodes)
RETAIL_MEMBER(FileStream,io::File,io::INonlinearStream*,m_file)
RETAIL_MEMBER(GroundQuery,BAPWrapperAiming,Vec3,m_groundQuery)
RETAIL_MEMBER(BridgeSegments,AIStrategicObjectManager,std::list<AIStrategicObjectManager::BridgeSegment*>,m_bridgeSegments)
RETAIL_MEMBER(VehicleGroups,AISettings,std::vector<int>,m_vehicleGroups)
RETAIL_MEMBER(ObjectCategories,AIStrategicObjectManager,std::vector<std::vector<AIStrategicObject*>>,m_objectsPerCategory)
RETAIL_MEMBER(SensingOverride,SensingAgent,bool,m_flag122)
RETAIL_MEMBER(SensingOverrideTime,SensingAgent,double,m_double124)
RETAIL_MEMBER(NavigationSpaceLeft,BotNavigation,float,m_spaceLeft)
RETAIL_MEMBER(NavigationSpaceRight,BotNavigation,float,m_spaceRight)
}}
namespace dice { namespace hfe { namespace ai {
IBFTimer::IBFTimer() {} IBFTimer::~IBFTimer() {}
IAIGame::IAIGame() {} IAIGame::~IAIGame() {}
IBFModuleCourier::IBFModuleCourier() {} IBFModuleCourier::~IBFModuleCourier() {}
IAIObjectEnvironment::IAIObjectEnvironment() {} IAIObjectEnvironment::~IAIObjectEnvironment() {}
}}}
static unsigned checks;
template<class A,class B> static void equal(const char* address,A actual,B expected)
{
    ++checks;
    if (ai_fixture::sameNumber(actual,expected)) return;
    std::fprintf(stderr,"AI tick fixture assertion %u at ELF %s: actual %.21Lg, expected %.21Lg\n",
                 checks,address,static_cast<long double>(actual),static_cast<long double>(expected));
    std::fflush(stderr); std::abort();
}
struct Timer : IBFTimer {
    double time=0;
    double getGameTime() const override { return time; }
    double getTimeIncrease() const override { return 1.0/60; }
    UpdateTimeScalar getUpdateTime() const override { std::abort(); }
    double getWallClockTime() const override { return 1; }
    void setPause(bool) override { std::abort(); }
    bool getPause() override { std::abort(); }
    void reset() override { std::abort(); }
};
struct Courier : IBFModuleCourier {
    void initSingletons() override { std::abort(); }
    void clearSingletons() override { std::abort(); }
    void aiMainInit() override { std::abort(); }
    void reset() override { std::abort(); }
    bool getAIMessageSettings(int,AIRadioMessageSettings&) override { std::abort(); }
    bool getVoiceFromAiMessageType(AIRadioMessageType,int&) override { return false; }
};
struct BotProbe : BotMain {
    explicit BotProbe(io::PlayerInput& input)
        : BotMain(nullptr,1,nullptr,0,0,nullptr,new BotMemory(),nullptr,1,nullptr,nullptr)
    { m_playerInput=&input; }
    void equipment(unsigned value) { this->*member(retail_seam::access::Equipment{})=value; }
};
template<class Entry> static void refuses(const char* address,Entry& entry,BotProbe* bot,BotScript* script=nullptr)
{
    bool ok=true,done=false;
    equal(address,r::execute(entry,script,bot,ok,done),true);
    equal(address,ok,false); equal(address,done,true);
}
#include "navigation_fixture.h"
#include "squad_tick_fixture.h"
#include "path_cost_fixture.h"
#include "cover_fixture.h"
#include "formation_fixture.h"
#include "grid_fixture.h"
#include "strategy_fixture.h"
#include "decision_fixture.h"
#include "sensing_fixture.h"
#include "mine_fixture.h"
#include "strategic_geometry_fixture.h"
#include "cover_random_fixture.h"
#include "squad_geometry_fixture.h"
#include "collision_fixture.h"
static void run(unsigned block)
{
    Timer timer; Courier courier;
    CommonSingletonServer::m_iBFTimer=&timer;
    CommonSingletonServer::m_iBFModuleCourier=&courier;
    std::aligned_storage<sizeof(AISettings),alignof(AISettings)>::type settingsStorage;
    AISettings* settings=reinterpret_cast<AISettings*>(&settingsStorage);
    CommonSingletonServer::m_iaiSettings=static_cast<IAISettings*>(settings);
    CommonSingletonServer::m_iaiSettingsModifier=static_cast<IAISettingsModifier*>(settings);
    new(settings) AISettings();
    InformationManager manager; informationManager=&manager;
    AIRandom random; random.init();
    io::PlayerInput input={}; BotProbe* bot=new BotProbe(input);
    if(block>=87 && block<=110) {
        const int rounding=std::fegetround();std::fesetround(FE_TONEAREST);
        if(block==87)grid_fixture::run();
        else if(block==88)strategy_fixture::run(*settings);
        else if(block==90)strategy_fixture::defence(*settings);
        else if(block==91)strategy_fixture::strengths(*settings);
        else if(block==92)decision_fixture::bail(input,*settings);
        else if(block==93)sensing_fixture::run(input,manager,*settings);
        else if(block==94)sensing_fixture::urgency(input,manager);
        else if(block==95)sensing_fixture::quadrants();
        else if(block==96)sensing_fixture::fire(input,manager);
        else if(block==97)mine_fixture::run();
        else if(block==98 || block==99)strategic_geometry_fixture::run(block);
        else if(block==100 || block==101)cover_random_fixture::run(block);
        else if(block==102)sensing_fixture::period(input,manager);
        else if(block==103)sensing_fixture::closeAndFront(input,manager);
        else if(block==104 || block==105)squad_geometry_fixture::run(block,timer,manager,*settings,bot);
        else if(block==106)collision_fixture::run(*settings);
        else if(block==107)strategy_fixture::states(*settings);
        else if(block==108)strategic_geometry_fixture::bridge(manager);
        else if(block==109)strategy_fixture::distribution(timer,manager,*settings,input);
        else if(block==110)squad_geometry_fixture::maneuver(*settings);
        else decision_fixture::run(timer,manager,*settings);
        std::fesetround(rounding);return;
    }
    if(block>=84 && block<=86) {
        const int rounding=std::fegetround();std::fesetround(FE_TONEAREST);
        formation_fixture::run(block,*settings);std::fesetround(rounding);return;
    }
    if(block>=81 && block<=83) {
        const int rounding=std::fegetround();std::fesetround(FE_TONEAREST);
        if(block==81)cover_fixture::run(timer,manager,*settings,input);
        else if(block==82)cover_fixture::squadOrder(timer,manager,*settings);
        else cover_fixture::formationForward(manager,*settings);
        std::fesetround(rounding);return;
    }
    if ((block>=68 && block<=73) || block==80) {
        const int rounding=std::fegetround();std::fesetround(FE_TONEAREST);
        path_cost_fixture::run(block);std::fesetround(rounding);return;
    }
    if ((block>=52 && block<=67) || (block>=74 && block<=79)) {
        const int rounding=std::fegetround();std::fesetround(FE_TONEAREST);
        squad_fixture_checks::run(block,bot,timer,manager,*settings);
        std::fesetround(rounding);
    } else if (block>=48 && block<=51) {
        const int rounding=std::fegetround();std::fesetround(FE_TONEAREST);
        navigation_fixture::run(block,bot,timer,manager,input);
        std::fesetround(rounding);
    } else if (block==0) {
        bool done=false;
        equal("002AA9D0",BoatControl::resetControls(bot,false,true,true,done),1);
        equal("002AAA10",done,true);
    } else if (block==1) {
        InformationReal equipment(nullptr,0,0,0,0);Vec2 direction={1,0};
        float mode=7,angle=8,sign=9,limit=10;
        equal("002AF057",CarControl::actionStatusDecision(bot,&equipment,direction,1,nullptr,mode,angle,sign,limit),0);
        equal("002AB9CE",mode,7);
    } else if (block==2) {
        Vec3 origin={0,0,0},axis={1,0,0};float front=3,back=4;
        CommonControls::updateSpaceWithObstacles(bot,origin,axis,front,back,0xFFFFFFFFu);
        equal("002AF4E8",front,3);equal("002AF4E8",back,4);
    } else if (block==3) {
        // Only radius is queried with an empty navigation obstacle list.
        struct Radius : IPIPhysicalKnown {
            Radius() : IPIPhysicalKnown(nullptr) {}
            float getRadius() override { return 1; }
        } physical;
        InformationReal equipment(nullptr,0,0,0,0);const Vec2 direction={1,0};
        float dot=7,angle=8,avoid=9,tangent=10;bool out=false,passing=false,seen=true,touch=false;
        unsigned obstacle=0xFFFFFFFFu,collided=0xFFFFFFFFu;
        equal("002AFF66",CommonControls::checkCollisions(bot,&equipment,&physical,direction,dot,angle,out,
            direction,direction,1,passing,obstacle,collided,seen,avoid,tangent,1,touch,static_cast<AvoidSide>(0),true),false);
        equal("002AF5E0",dot,0);equal("002AF5E5",seen,false);
    } else if (block==4) {
        const Vec3 zero={0,0,0};bool stop=true;
        equal("002B0907",CommonControls::checkSlowDown(nullptr,nullptr,zero,0,zero,stop),9999);
        equal("002AFFA3",stop,false);
    } else if (block==6) {
        BAPAAimAtObject3d aim(bot,0xFFFFFFFFu,{0,0,0},new BAPConFalse(),0,0,0,0);
        EntryHeliAimAt entry;refuses("002B63D0",entry,bot,&aim);
    } else if (block==7) {
        BAPAAimAtPoint aim(nullptr,nullptr,{0,0,1},new BAPConFalse(),0,0,nullptr,nullptr);
        EntryKeyTurretAimAt entry;refuses("002B9550",entry,bot,&aim);
    } else if (block==5) { EntryBoatMoveToDirection entry;refuses("002B31BA",entry,bot); } else if (block==8) { EntryMoveToMedium entry;refuses("002BB192",entry,bot); } else if (block==9) { EntryMoveToMediumBoat entry;refuses("002BC252",entry,bot); } else if (block==10) { EntryMoveToMediumSoldier entry;refuses("002BCFC5",entry,bot); } else if (block==11) { EntryMoveToObjectMedium entry;refuses("002BDEA9",entry,bot); } else if (block==12) { EntryMoveToObjectMediumBoat entry;refuses("002BEE3C",entry,bot); } else if (block==13) { EntryMoveToObjectMediumSoldier entry;refuses("002BFABD",entry,bot); }
    else if (block==14) {
        SensingAgent* agent=new SensingAgent(bot,1);
        equal("001BD338",agent->isForward(-1,{1,0}),false);
        equal("001BD286",agent->isForward(1,{0,0}),false);
        equal("001BD311",agent->isForward(1,{1,0}),true);
        equal("001BD311",agent->isForward(1,{-1,0}),false);
        equal("001BD401",agent->isBehind(1,{1,0}),true);
        equal("001BD401",agent->isBehind(1,{-1,0}),false);
        equal("001BD311",agent->isForward(1,{std::numeric_limits<float>::quiet_NaN(),0}),false);
#if defined(__x86_64__)
    } else if (block==15) {
        WPCloseTo* point=new WPCloseTo(0xFFFFFFFFu,10);
        equal("001B8E78..001B8E9E",point->modifyMaxSpeed(2),2);
        InformationReal* stationary=new InformationReal(nullptr,0,0,0,0);
        point->m_target=manager.getPool()->acquire(stationary);
        point->m_distanceSq=5;
        equal("001B8E8D..001B8E9C",point->modifyMaxSpeed(2),0);
        point->m_distanceSq=20;
        equal("001B8E8D..001B8E9C",point->modifyMaxSpeed(2),2);
        point->m_radius=std::numeric_limits<float>::quiet_NaN();
        equal("001B8E8D..001B8E9C",point->modifyMaxSpeed(2),2);
        InformationReal* info=new InformationReal(nullptr,0,0,0,0);
        // Match the live-return fixture: this base constructor does not query an engine object.
        struct Speed : IPIMobileReal {
            Speed(Information* info) : IPIMobileReal(info) {}
            CoordinateScalar getSpeedMagnitude() override { return bf2x87::wide(1)+bf2x87::wide(9.31322574615478515625e-10f); }
        };
        info->setMobile(new Speed(info));
        point->m_target=manager.getPool()->acquire(info);
        point->m_radius=10;
        point->m_distanceSq=5;
        const long double speed=1.0L+9.31322574615478515625e-10L;
        equal("001B8EEB..001B8EE0",point->modifyMaxSpeed(2),speed);
        point->m_radius=-5;point->m_distanceSq=-3;
        volatile long double expected=speed*static_cast<long double>(1.33f);
        expected=expected*-3.0L;expected=expected/-5.0L;
        equal("001B8EC8..001B8EE0",point->modifyMaxSpeed(2),expected);
        point->m_radius=10;point->m_distanceSq=5;
        equal("001B8EDC..001B8EE0",point->modifyMaxSpeed(std::numeric_limits<float>::quiet_NaN()),speed);
        point->m_radius=std::numeric_limits<float>::quiet_NaN();
        equal("001B8EBF",point->modifyMaxSpeed(2),2);
    } else if (block==16) {
        // The first production call consumes word 623, then refills for its second draw.
        random.init();
        for (unsigned i=0;i<623;++i) random.next();
        StrategicFixture object;
        for (unsigned i=0;i<700;++i) {
            AIRandom expectedRandom=random;
            const unsigned first=expectedRandom.next(),second=expectedRandom.next();
            volatile long double turn=static_cast<long double>(first)*static_cast<long double>(2.32830644e-10f);
            volatile long double angle=turn+turn;angle=angle*static_cast<long double>(3.14159274f);
            const float argument=static_cast<float>(angle);
            volatile long double draw=static_cast<long double>(second)*static_cast<long double>(2.32830644e-10f);
            volatile long double radius=static_cast<long double>(.9f)-.5L;
            radius=draw*radius;radius=.5L+radius;radius=radius*5.0L;
            const float distance=static_cast<float>(radius);
            auto library=[&](bf2x87::transcendental::Op op) {
                const auto value=bf2x87::libraryResult(op,argument);
                long double result=0;
                std::memcpy(&result,&value.sig,8);
                std::memcpy(reinterpret_cast<unsigned char*>(&result)+8,&value.se,2);
                return result;
            };
            const long double sine=library(bf2x87::transcendental::Op::ScalarSin);
            const float sx=static_cast<float>(sine),zero=static_cast<float>(sine*0.0L);
            const long double cosine=library(bf2x87::transcendental::Op::ScalarCos);
            volatile long double x=cosine*0.0L;x=x+sx;x=x*distance;x=x+1.0L;
            volatile long double y=cosine*0.0L;y=y+zero;y=y*distance;y=y+2.0L;
            volatile long double z=cosine*1.0L;z=z+zero;z=z*distance;z=z+3.0L;
            Vec3 position={1,2,3};object.randomizeControlpointPos(5,.9f,position);
            equal("00342B2B",position.x,static_cast<float>(x));
            equal("00342B2D",position.y,static_cast<float>(y));
            equal("00342B30",position.z,static_cast<float>(z));
            equal("00342A62",random.next(),expectedRandom.next());
        }
    } else if (block==17) {
        // The same registry setup as every other block; these collaborators query no game object.
        auto* object=new plane_fixture::Object();
        auto* info=new InformationReal(object,0,0,0,0);
        auto* controls=new IPIControlInfo(info);
        auto* mobile=new plane_fixture::Mobile();
        const Mat4 identity={{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}};
        const Vec3 forward={0,0,1},right={1,0,0},up={0,1,0};
        input.mappingFlags=15;
        equal("002CF3B3",PlaneControl::towardsDirection(forward,100,&input,identity,0,100,false,
            forward,right,up,mobile,controls,.6f,43,false),true);
        equal("002CF339",input.inputs[0],.6f);
        equal("002CF35F",input.inputs[1],0);
        equal("002CF383",input.inputs[2],0);
        equal("002CF3A7",input.inputs[3],0);
        bool wrapped=true;
        equal("002D017B",PlaneControl::roll(0,100,&input,identity,100,false,forward,right,up,
            forward,right,up,controls,.8f,false,wrapped),1);
        equal("002D0206",wrapped,false);
        equal("002D0107",input.inputs[0],.8f);
        equal("002D0170",std::isfinite(input.inputs[1])&&std::isfinite(input.inputs[2])
            &&std::isfinite(input.inputs[3]),true);
    } else if (block==18) {
        EntryPlaneMoveToDirection entry; refuses("002C2921..002C2933",entry,bot);
    } else if (block==20) {
        const Vec3 direction={0,0,1},acceleration={0,0,0};
        equal("002CA835",HeliControl::aimAtDirection(bot,direction,1,1,acceleration,0),0);
    } else if (block==21) {
        BAPAAimAtObject3d aim(bot,0xFFFFFFFFu,{0,0,0},new BAPConFalse(),0,0,0,0);
        EntryPlaneAimAt entry;refuses("002BFD24",entry,bot,&aim);
    } else if (block==22) {
        EntryTankMoveToDirection entry;refuses("002C486E",entry,bot);
    } else if (block==23) {
        BAPATurnTowardsDirection turn({0,0,1},1,new BAPConFalse(),0,0);
        EntryTankTurnTo entry;refuses("002C5FD0",entry,bot,&turn);
    } else if (block==24) {
        BAPATurnTowardsDirection turn({0,0,1},1,new BAPConFalse(),0,0);
        EntryTurnToMedium entry;refuses("002C7F2F",entry,bot,&turn);
    } else if (block==25) {
        equal("002C9BC0",HeliControl::moveToPoint(bot,{0,0,1},1,{0,0,0}),0);
    } else if (block==26) {
        InformationReal equipment(nullptr,0,0,0,0);
        float mode=7,angle=8,sign=9,limit=10;
        equal("002D4AE7",TankControl::actionStatusDecision(bot,&equipment,{0,1},1,nullptr,mode,angle,sign,limit),0);
        equal("002D13EE",mode,7);equal("002D13EE",angle,8);
        equal("002D13EE",sign,9);equal("002D13EE",limit,10);
    } else if (block==27) {
        auto* object=new plane_fixture::Object();
        struct View : plane_fixture::InformationView {
            View(IAIObject* owner) : InformationView(owner) {}
            CoordinateScalar getAltitude() override { return 0; }
            CoordinateScalar getAltitude(const Vec3&) override { return 100; }
        };
        auto* info=new View(object);info->setControlInfo(new IPIControlInfo(info));
        info->setMobile(new plane_fixture::Mobile());
        info->position={.0001f,.1f,-.3f};
        info->facing={.12345f,0,.98765f};
        const Vec3 expectedTarget=takeoffPositionInstructions(info->facing,info->position);
        input.mappingFlags=15;
        const Vec3 forward={0,0,1},right={1,0,0},up={0,1,0};
        equal("002CDB00..002CDF8C",PlaneControl::towardsPoint(bot,info,{0,0,200},1,forward,right,up,100,&input),true);
        equal("002CDF8C",input.inputs[0],1);
        equal("002CDF8C",std::isfinite(input.inputs[1])&&std::isfinite(input.inputs[2])&&std::isfinite(input.inputs[3]),true);
        const Vec3 actualTarget=bot->getTakeOffPosition();
        equal("002CE086..002CE24C takeoff X",actualTarget.x,expectedTarget.x);
        equal("002CE086..002CE24C takeoff Y",actualTarget.y,expectedTarget.y);
        equal("002CE086..002CE24C takeoff Z",actualTarget.z,expectedTarget.z);
    } else if (block==28) {
        auto* info=new plane_fixture::InformationView(nullptr);
        bot->equipment(manager.getPool()->acquire(info));
        Vec2 avoid={7,8},obstaclePosition={9,10};unsigned obstacle=42;
        float offset=11,radius=12;bool damaged=true;
        equal("002CBEB3",updateInfantryMoveToPosWithObstacles(bot,{0,0},{0,0,0},0xFFFFFFFFu,
            avoid,obstacle,offset,obstaclePosition,radius,damaged,nullptr,false),false);
        equal("002CBEB3",avoid.x,7);equal("002CBEB3",offset,11);equal("002CBEB3",obstacle,42u);
    } else if (block==29) {
        FireCorrectionData correction;
        correction.m_flag4=false;correction.m_flag5=false;correction.m_flag6=false;
        correction.m_double72=17;correction.m_vec44={7,8,9};
        correction.m_shotTarget=&input;
        correction.newTarget(0);
        equal("001A21A1",correction.m_flag5,true);equal("001A21A5",correction.m_flag4,true);
        equal("001A21A9",correction.m_flag6,true);equal("001A21AD",correction.m_double72,-1);
        equal("001A21D1",correction.m_vec44.x,0);equal("001A21D4",correction.m_vec44.y,0);
        equal("001A21D7",correction.m_vec44.z,0);equal("001A21F4",correction.m_shotTarget==nullptr,true);
    } else if (block==30) {
        bot->*member(retail_seam::access::FiringTarget{})=42;
        bot->*member(retail_seam::access::FiringTime{})=17;
        bot->setFiringTarget(42);
        equal("0018C60F",bot->getFiringTarget(),42u);
        equal("0018C60F",bot->getFiringTargetTime(),17);
    } else if (block==31) {
        FormationGame game;CommonSingletonServer::m_iaiGame=&game;
        auto* squad=new SquadCoordinator(0,0);
        timer.time=13.25;squad->requestRepair({7,8,9});
        equal("001A496B",squad->isRepairRequested(),true);
        equal("001A4985",squad->getRepairRequestPos().x,7);
        equal("001A498B",squad->getRepairRequestPos().y,8);
        equal("001A498E",squad->getRepairRequestPos().z,9);
        equal("001A49AE",squad->*member(retail_seam::access::RepairDeadline{}),73.25);
        const int rounding=std::fegetround();
        std::fesetround(FE_TONEAREST);
        // Addition first rounds to binary80, then to the deadline's binary64 field.
        // A direct binary64 addition rounds upward for the midpoint-plus-tail case.
        const double times[]={.1,0x1p-48+0x1p-100};
        for (double time:times) {
            timer.time=time;
            squad->requestRepair({.1f,-.3f,.7f});
            equal("001A49A8..001A49AE",squad->*member(retail_seam::access::RepairDeadline{}),
                  repairDeadlineInstructions(time));
        }
        volatile double midpointTail=times[1],interval=60;
        equal("001A49AE double rounding discriminator",
              repairDeadlineInstructions(midpointTail)!=midpointTail+interval,true);
        std::fesetround(rounding);
    } else if (block==32) {
        FormationGame game;CommonSingletonServer::m_iaiGame=&game;
        auto* squad=new SquadCoordinator(0,0);
        squad->*member(retail_seam::access::MissionType{})=0;
        squad->*member(retail_seam::access::MissionPosition{})={1.1920929e-07f,0,0};
        equal("001A6A20",squad->isSameMission(static_cast<BotSquad::OrderType>(0),{-1e-20f,0,0},nullptr),false);
        equal("001A6A56",squad->isSameMission(static_cast<BotSquad::OrderType>(0),{0,0,0},nullptr),true);
        equal("001A6A20",squad->isSameMission(static_cast<BotSquad::OrderType>(0),
            {std::numeric_limits<float>::quiet_NaN(),0,0},nullptr),false);
    } else if (block==33) {
        FormationGame game;CommonSingletonServer::m_iaiGame=&game;
        auto* squad=new SquadCoordinator(0,0);
        (squad->*member(retail_seam::access::SquadMembers{})).push_back(nullptr);
        squad->*member(retail_seam::access::SquadLeader{})=0;
        squad->requestMission(static_cast<BotSquad::OrderType>(0),{0,0,0},nullptr,false);
        equal("001A7035",squad->getSquadLeaderGotoPos().x,0);
    } else if (block==34) {
        auto* agent=new SensingAgent(bot,1);
        equal("001BDA81",agent->quadInFocus(-1),false);
    } else if (block==35) {
        // Retain the same timer/settings/registry/BotMain setup as the other children.
        // ELF 00324341..003243F0 sizes SAI::m_bots from getMaxNBots(), whose
        // settings default is -1. Supply the capacity before constructing SAI.
        settings->setMaxNBots(static_cast<int>(bot->getBotId())+1);
        BotBehaviourManager behaviours;
        SAI sai(1,0,0,{0,0},{0,0});
        AIStrategicObjectManager objects;
        StrategicFixture previous,current;
        objects.addStrategicObject(&current);
        const int id=bot->getBotId();
        SAI::BotInfo record(bot);
        record.m_currentlyOccupiedSquare=0;
        for (bool attacker:{true,false}) {
            previous.setAttack(attacker,1);current.setAttack(!attacker,1);
            current.getAvailableAttackers(1).clear();current.getAvailableDefenders(1).clear();
            previous.getAssignedUnits(1).insert(id);
            auto iterator=previous.getAssignedUnits(1).begin();
            record.m_currentlyOrderedSquare=7;record.m_double14=.1;
            record.removeAssigned(&previous,iterator,false,&sai);
            equal("0032F6B8 assigned iterator advances",iterator==previous.getAssignedUnits(1).end(),true);
            equal("0032F703 assignment removed",previous.getAssignedUnits(1).empty(),true);
            equal("0032F7D1..0032F811 removed-object attacker role",
                  current.getAvailableAttackers(1).count(id),attacker ? 1u : 0u);
            equal("0032F847 removed-object defender role",
                  current.getAvailableDefenders(1).count(id),attacker ? 0u : 1u);
            equal("0032F7A0 order cleared",record.m_currentlyOrderedSquare,-1);
            equal("0032F7A7 timestamp cleared",record.m_double14,0);
        }
    } else if (block==36) {
        BAPARunOverObject action(0,0,0);
        bool ok=false,done=true;
        equal("001DF544 missing equipment",action.execute(bot,ok,done),false);
        equal("001DF4ED",ok,true);equal("001DF4F6",done,false);
    } else if (block==37) {
        const int rounding=std::fegetround();
        std::fesetround(FE_TONEAREST);
        QuadTree tree(0);tree.clean();
        auto* polygons=new Polygon[1];
        auto* vertices=new Vec3[3]{{0,0,0},{.13f,0,.37f},{1,0,0}};
        auto* indices=new unsigned int[3]{0,1,2};
        tree.*member(retail_seam::access::TreePolygons{})=polygons;
        tree.*member(retail_seam::access::TreeVertices{})=vertices;
        tree.*member(retail_seam::access::TreeIndices{})=indices;
        tree.*member(retail_seam::access::TreePolygonCount{})=1;
        tree.*member(retail_seam::access::TreeVertexCount{})=3;
        tree.*member(retail_seam::access::TreeIndexCount{})=3;
        polygons[0].vertexCount=3;polygons[0].m_material=0;polygons[0].cluster=0;
        polygons[0].vertexOffset=0;polygons[0].m_normal={0,1,0};
        QuadTreeNode node;
        for (unsigned& child:node.m_children) child=0;
        // ELF 003125A1..00312650: the first edge's live cross is negative, while
        // separately rounded binary32 products cancel to zero. The other edges contain it.
        equal("00312650 live half-plane",node.polygonInside({.091f,.259f},0,&tree,0),true);
        // ELF 00312803..00312809 rejects this vertex: 1 + 3*2^-25 < 1 + 2^-23.
        // Equality passes; unordered sets CF and takes JB, rejecting the vertex.
        volatile float minimumValues[]={1,0},vertexX=1.00000011920928955078125f;
        volatile float sizes[]={0x1.8p-24f,0x1p-23f,std::numeric_limits<float>::quiet_NaN()};
        const Vec2 minimum={minimumValues[0],minimumValues[1]};
        polygons[0].vertexCount=1;vertices[0]={vertexX,minimumValues[1],minimumValues[1]};
        equal("00312805 live upper bound",nav_mesh_arithmetic::vertexInside(minimum,sizes[0],vertices[0]),false);
        equal("00312805 equal upper bound",nav_mesh_arithmetic::vertexInside(minimum,sizes[1],vertices[0]),true);
        equal("00312805 unordered upper bound",nav_mesh_arithmetic::vertexInside(minimum,sizes[2],vertices[0]),false);
        // The complete function still accepts: its square corners were stored as
        // floats at 003124C4/003124D5. Phase 3's segment pass (00312787) reaches
        // a zero-length polygon edge. lineIntersect's zero-denominator arm
        // (0036B40B..0036B451) returns the origin; linePointOnSegment then accepts
        // its 0.001 near-start test at 0036B871, independently of phase 1's bound.
        equal("00312787 degenerate edge proximity",node.polygonInside(minimum,sizes[0],&tree,0),true);
        tree.*member(retail_seam::access::TreeLeafLimit{})=20;
        tree.*member(retail_seam::access::TreeDepthLimit{})=4;
        tree.*member(retail_seam::access::TreeBuildDepth{})=0;
        unsigned count=0;const std::vector<unsigned> ids={0};
        equal("003129C9 empty leaf refuses",node.create(&tree,count,{.1f,.3f},.7f,0,ids,0),false);
        equal("00312A05 empty leaf reserves no node",count,0u);
        equal("00312A02 populated leaf",node.create(&tree,count,{.1f,.3f},.7f,0,ids,1),true);
        equal("00312A05 leaf reserves one node",count,1u);
        equal("00312A0F leaf byte count",node.m_polygonCount,1);
        std::fesetround(rounding);
    } else if (block==38 || block==39) {
        // Each importer gets an independent child and the existing registry/timer setup.
        // One polygon exercises the actual File reader, combat callbacks, arrays and stores.
        for (unsigned refuseAt:{0u,2u}) {
            GTSStream stream;GTSCombatArea environment;environment.refuseAt=refuseAt;
            CommonSingletonServer::m_iaiObjectEnvironment=&environment;
            stream.append(3u);stream.append(1u);
            const Vec3 raw={.13f,.37f,.91f};
            const DoubleVec3 precise={.13+0x1p-42,.37-0x1p-42,.91+0x1p-42};
            if (block==38) {
                stream.append(Vec2{-.3f,-.7f});stream.append(Vec2{1.1f,1.3f});
                for (Vec3 vertex:{Vec3{0,0,0},Vec3{.13f,0,.37f},Vec3{1,0,0}}) stream.append(vertex);
            } else {
                for (double bound:{-.3,-.7,1.1,1.3}) stream.append(bound);
                for (DoubleVec3 vertex:{DoubleVec3{0,0,0},DoubleVec3{.13,0,.37},DoubleVec3{1,0,0}}) stream.append(vertex);
            }
            for (unsigned index:{0u,1u,2u}) stream.append(index);
            if (block==38) stream.append(raw);else stream.append(precise);
            stream.append(static_cast<unsigned char>(2));
            for (unsigned i=0;i<3;++i) stream.append(0xFFFFFFFFu);
            QuadTree tree(0);tree.clean();
            tree.*member(retail_seam::access::TreeLeafLimit{})=20;
            tree.*member(retail_seam::access::TreeDepthLimit{})=4;
            tree.*member(retail_seam::access::TreeBuildDepth{})=0;
            {
                io::File file;file.*member(retail_seam::access::FileStream{})=&stream;
                if (block==38) tree.readGTSDataFromFile(file);else tree.readGTSDataFromFileDoubles(file);
            }
            const Vec3 floatInput=block==38 ? raw : Vec3{static_cast<float>(precise.x),static_cast<float>(precise.y),static_cast<float>(precise.z)};
            const Vec3 expected=gtsFloatInstructions(floatInput);
            const Polygon* polygon=tree.getPolygon(0);
            equal("003025D1/003038E7 float normal X",polygon->m_normal.x,expected.x);
            equal("003025D1/003038E7 float normal Y",polygon->m_normal.y,expected.y);
            equal("003025D1/003038E7 float normal Z",polygon->m_normal.z,expected.z);
            equal("00302550/003037A4 combat material",polygon->m_material,refuseAt ? 0 : 3);
            equal("00302456/003035C0 vertex count",polygon->vertexCount,3);
            equal("00302456/003035C0 first index",polygon->vertexOffset,0u);
            equal("00302423/0030358D combat initialization",environment.initializes,1u);
            equal("003024BE/00303699 short-circuit combat queries",environment.queries,refuseAt ? 2u : 3u);
            equal("0030265C/00303969 complete payload",stream.position,stream.bytes.size());
            equal("File owns one stream reference",stream.releases,1u);
            equal("003026F0/00303981 tree construction",tree.*member(retail_seam::access::TreeNodeCount{}),block==38 ? 1u : 0u);
            if (block==39) {
                const DoublePolygon* polygonDouble=tree.getPolygonDouble(0);
                const DoubleVec3 expectedDouble=gtsDoubleInstructions(precise);
                equal("00303A28 double normal X",polygonDouble->m_normal.x,expectedDouble.x);
                equal("00303A20 double normal Y",polygonDouble->m_normal.y,expectedDouble.y);
                equal("00303A25 double normal Z",polygonDouble->m_normal.z,expectedDouble.z);
                equal("0030379E double material",polygonDouble->m_material,refuseAt ? 0 : 3);
            }
        }
    } else if (block==40) {
        struct Ground : GTSCombatArea {
            unsigned traces=0;bool hit=true;Vec3 end={0,0,0};
            bool collideLineWithWorld(const Vec3&,const Vec3& to,AIObjectPredicate*,Vec3* point) override {
                ++traces;end=to;point->y=.37f;return hit;
            }
        } environment;
        CommonSingletonServer::m_iaiObjectEnvironment=&environment;
        InformationReal target(nullptr,0,0,0,0);
        const unsigned handle=manager.getPool()->acquire(&target);
        BAPWrapperAiming action(nullptr,nullptr,nullptr,0,handle,false);
        action.*member(retail_seam::access::GroundQuery{})={1.1920928955078125e-7f,0,0};
        const Vec3 query={-0x1p-50f,0,0};float level=8;
        equal("001F8D87 live cache difference",action.getGroundLevelAtPos(bot,query,level),true);
        equal("001F8EAA trace dispatched",environment.traces,1u);
        equal("001F8E7B below Y store",environment.end.y,static_cast<float>(static_cast<long double>(query.y)-2));
        equal("001F8EBA hit Y published",level,.37f);
        equal("001F8DDE cached hit",action.getGroundLevelAtPos(bot,query,level),true);
        equal("001F8DDE cache avoids trace",environment.traces,1u);
        environment.hit=false;level=8;
        equal("001F8EAF trace refusal",action.getGroundLevelAtPos(bot,{1,0,0},level),false);
        equal("001F8EAF refusal preserves level",level,8);
        equal("001F8DDE refusal preserves cache",action.getGroundLevelAtPos(bot,query,level),true);
        equal("001F8DDE previous cache value",level,.37f);
        environment.hit=true;
        const Vec3 unordered={std::numeric_limits<float>::quiet_NaN(),0,0};
        action.getGroundLevelAtPos(bot,unordered,level);action.getGroundLevelAtPos(bot,unordered,level);
        equal("001F8D8B unordered query always traces",environment.traces,4u);
    } else if (block==41) {
        struct BridgeObject : plane_fixture::Object {
            unsigned handle=0;Mat4 facing={{1,0,0,0,0,1,0,0,.13f,.37f,.91f,0,0,0,0,1}};
            unsigned getHandle(int side) const override { if (side!=1) std::abort();return handle; }
            const Mat4& getTransformation() const override { return facing; }
        } first,second;
        struct Physical : IPIPhysicalKnown {
            Physical(Information* info) : IPIPhysicalKnown(info) {}
            float getRadius() override { return .13f; }
        };
        plane_fixture::InformationView own(&first),other(&second);
        own.position={.1f,.3f,.7f};other.position={.31f,-.17f,.91f};
        own.setPhysical(new Physical(&own));other.setPhysical(new Physical(&other));
        first.handle=manager.getPool()->acquire(&own);second.handle=manager.getPool()->acquire(&other);
        AIStrategicObjectManager objects;
        AIStrategicObjectManager::BridgeSegment a,b;
        a.m_object=&first;b.m_object=&second;a.isDestroyed=b.isDestroyed=true;
        auto& segments=objects.*member(retail_seam::access::BridgeSegments{});
        segments.push_back(&a);segments.push_back(&b);
        objects.resetBridges();
        long double square;const Vec3 expected=bridgeDirectionInstructions(other.position,own.position,square);
        equal("00349B01 destruction reset",a.isDestroyed,false);
        equal("00349D93 bridge direction X",a.m_position.x,expected.x);
        equal("00349D96 bridge direction Y",a.m_position.y,expected.y);
        equal("00349D99 bridge direction Z",a.m_position.z,expected.z);
        segments.pop_back();a.isDestroyed=true;objects.resetBridges();
        equal("00349B01 singleton reset",a.isDestroyed,false);
        equal("00349CF6 no neighbour facing X",a.m_position.x,first.facing.m[8]);
        equal("00349CF9 no neighbour facing Y",a.m_position.y,first.facing.m[9]);
        equal("00349CFC no neighbour facing Z",a.m_position.z,first.facing.m[10]);
        segments.clear();
    } else if (block==42) {
        const Vec3 point={.13f,.37f,.91f};
        BAPVariable<Vec3> output(nullptr,{0,0,0}),direction(nullptr,{1,2,3});
        BAPVariable<bool> valid(nullptr,false);
        for (bool continuous:{false,true}) {
            BAPWrapperLookAt action(point,&output,continuous,&direction,&valid);
            bool ok=false,done=false;
            equal("001FAD45 fixed point",action.execute(bot,ok,done),true);
            equal("001FAD53 fixed point succeeds",ok,true);equal("001FAD5A continuity",done,!continuous);
            equal("001FAD6C fixed X",output.m_value.x,point.x);
            equal("001FAD6F fixed Y",output.m_value.y,point.y);equal("001FAD72 fixed Z",output.m_value.z,point.z);
            equal("001FAD75 direction preserved",direction.m_value.x,1);
            equal("001FAD75 valid preserved",valid.m_value,false);
        }
        BAPWrapperLookAt missing(0,&output,false,true,&direction,&valid);
        bool ok=true,done=false;
        equal("001FAD20 missing target",missing.execute(bot,ok,done),true);
        equal("001FAD2C missing target refuses",ok,false);equal("001FAD2F missing target done",done,true);
    } else if (block==43) {
        struct Gravity : StrategicFixture {
            bf2x87::Real value=bf2x87::wide(1);
            CoordinateScalar gravity(const Vec3&,int) override { return value; }
        } first,second;
        first.addAllowedVehicleGroup(0);second.addAllowedVehicleGroup(0);
        second.value=bf2x87::wide(1)+bf2x87::wide(0x1p-60);
        (settings->*member(retail_seam::access::VehicleGroups{})).push_back(0);
        AIStrategicObjectManager objects;
        objects.addStrategicObject(&first);objects.addStrategicObject(&second);
        (objects.*member(retail_seam::access::ObjectCategories{})).push_back({&first,&second});
        const Vec3 position={.13f,.37f,.91f};
        equal("00344E52 live gravity comparison",objects.getClosestObject(position,1)==&second,true);
        equal("00344EFC status-filtered live comparison",objects.getClosestObject(position,1,false)==&second,true);
        equal("00344EEE status-zero refusal",objects.getClosestObject(position,1,true)==nullptr,true);
        equal("00344FFE equipment-filtered live comparison",objects.getClosestObject(position,0,-1,1)==&second,true);
        equal("0034512B category live comparison",objects.getClosestObjectinCategory(position,1,0,0,-1)==&second,true);
        second.value=bf2x87::wide(std::numeric_limits<float>::quiet_NaN());
        equal("00344E56 unordered candidate skipped",objects.getClosestObject(position,1)==&first,true);
        first.value=second.value;
        equal("00344E69 no ordered candidate",objects.getClosestObject(position,1)==nullptr,true);
    } else if (block==44) {
        struct KnownObject : plane_fixture::Object {
            Vec3 position={.13f,.37f,.91f};Mat4 transform={{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}};
            int getSide() const override { return 2; }
            const Vec3& getPosition() const override { return position; }
            const Mat4& getTransformation() const override { return transform; }
        } object;
        struct Known : InformationKnown {
            bf2x87::Real security=bf2x87::wide(0);std::vector<double> updates;
            Known(IAIObject* object) : InformationKnown(object,0,.1,.37f,0,0,1) {}
            using InformationKnown::setTime;
            CoordinateScalar getSecurity() override { return security; }
            bool setTime(double time) override { updates.push_back(time);return updates.size()==2; }
            void baseTime(double value) { m_time=value; }
            double baseTime() const { return m_time; }
        } known(&object);
        SCurve curve;
        const double now=.13,previous=.1;const float degeneration=.37f;float age,argument;
        __asm__ volatile("fldl %2; fsubl %3; fstps %0; flds %0; fdivs %4; fstps %1"
            :"=m"(age),"=m"(argument):"m"(now),"m"(previous),"m"(degeneration):"st");
        const long double interpolated=curveInstructions(argument,SCurve::curveValues);long double expected;
        const float one=1;
        __asm__ volatile("fldt %1; fsubrs %2; fstpt %0":"=m"(expected):"m"(interpolated),"m"(one):"st");
        equal("002DB9AA live timed security",known.InformationKnown::getSecurity(now),expected);
        equal("002DB9AA return distinguishes binary32",expected!=static_cast<float>(expected),true);
        timer.time=now;
        equal("002DB94D live security forwarding",known.InformationKnown::getSecurity(),expected);
        const float target=.5f;
        known.security=bf2x87::wide(target)-bf2x87::wide(0x1p-31);known.baseTime(17);
        equal("002DBD75 live comparison accepts",known.setTime(now,target),true);
        equal("002DBD8D/002DBDD5 both virtual updates",known.updates.size(),2u);
        equal("002DBD89 first time",known.updates[0],now);
        double backdated;
        __asm__ volatile("flds %2; fmuls %3; fld1; fdivp; fsubrl %1; fstpl %0"
            :"=m"(backdated):"m"(now),"m"(target),"m"(degeneration):"st","st(1)");
        equal("002DBDBD backdated argument",known.updates[1],backdated);
        equal("002DBDC8 base time reset",known.baseTime(),-1);
        known.updates.clear();known.security=bf2x87::wide(target);
        equal("002DBD75 equal security refuses",known.setTime(now,target),false);
        equal("002DBD77 refusal has no update",known.updates.empty(),true);
        known.security=bf2x87::wide(std::numeric_limits<float>::quiet_NaN());
        equal("002DBD75 unordered security accepts",known.setTime(now,target),true);
        equal("002DBDD5 unordered security invokes both updates",known.updates.size(),2u);
        known.updates.clear();known.baseTime(17);
        equal("002DBD9D zero target",known.setTime(now,-0.0f),true);
        equal("002DBDA8 positive zero timestamp",std::signbit(known.getTimeStamp()),false);
        equal("002DBDA8 zero timestamp",known.getTimeStamp(),0);
        equal("002DBDAB zero path preserves base time",known.baseTime(),17);
        equal("002DBD8D zero path has one update",known.updates.size(),1u);
        known.updates.clear();known.security=bf2x87::wide(0);
        equal("002DBD75 unordered target accepts",known.setTime(now,std::numeric_limits<float>::quiet_NaN()),true);
        equal("002DBDBD unordered backdate",std::isnan(known.updates[1]),true);
    } else if (block==45) {
        struct AimingBot : BotProbe {
            explicit AimingBot(io::PlayerInput& input) : BotProbe(input) {}
            SensingAgent* agent=nullptr;
            SensingAgent* getSensingAgent() override { return agent; }
        };
        AimingBot* aimingBot=new AimingBot(input);
        SensingAgent* agent=new SensingAgent(aimingBot,1);aimingBot->agent=agent;
        timer.time=.13;
        BAPWrapperAiming action(nullptr,nullptr,nullptr,0,0,false);
        bool ok=true,done=false;
        equal("001F8F8C sensing override precedes refusal",action.execute(aimingBot,ok,done),true);
        equal("001F9CE3 missing shooter refuses",ok,false);
        equal("001F9CE6 missing shooter completes",done,true);
        equal("001BE0F0 override publication",agent->*member(retail_seam::access::SensingOverride{}),true);
        equal("001BE103 override timestamp",agent->*member(retail_seam::access::SensingOverrideTime{}),timer.time);
    } else if (block==46) {
        auto* information=new InformationReal(nullptr,1u<<ITSoldier,0,0,0);
        bot->equipment(manager.getPool()->acquire(information));
        BotNavigation* const navigation=bot->getBotNavigation();
        navigation->*member(retail_seam::access::NavigationSpaceLeft{})=.13f;
        navigation->*member(retail_seam::access::NavigationSpaceRight{})=.73f;
        timer.time=.13;
        bot->setFriendsInLineOfFireTime(-.8699999999999999);
        bot->setAvoidSide(1);
        bot->postPlanExecution();
        equal("001893AD recent contact changes avoidance side",bot->getAvoidSide(),2);
        timer.time=std::numeric_limits<double>::quiet_NaN();
        bot->postPlanExecution();
        equal("001893AF unordered elapsed clears avoidance",bot->getAvoidSide(),0);
        bot->setAvoidSide(1);
        timer.time=2.13;bot->setFriendsInLineOfFireTime(.13);
        bot->postPlanExecution();
        equal("001893AF expired contact clears avoidance",bot->getAvoidSide(),0);
    } else if (block==47) {
        SecurityWeapon weapon;
        const double previous=.1,now=.13,fifth=.2;
        timer.time=previous;
        WeaponInfoKnown known(&weapon);
        equal("002DD420 constructor samples",weapon.samples,6u);
        SCurve curve;
        float argument;
        // ELF 002DDA97..002DDAA3: double age and constant, one float argument store.
        __asm__ volatile("fldl %1; fsubl %2; fmull %3; fstps %0"
            :"=m"(argument):"m"(now),"m"(previous),"m"(fifth):"st");
        const long double interpolated=curveInstructions(argument,SCurve::curveValues);
        const float one=1;long double expected;
        __asm__ volatile("fldt %1; fsubrs %2; fstpt %0"
            :"=m"(expected):"m"(interpolated),"m"(one):"st");
        equal("002DDAB7 live timed weapon security",known.getSecurity(now),expected);
        equal("002DDAB7 distinguishes binary32 return",expected!=static_cast<float>(expected),true);
        timer.time=now;
        equal("002DDA73 live weapon security forwarding",known.getSecurity(),expected);
        equal("002DDA73 no weapon resampling",weapon.samples,6u);
        equal("002DDAB7 negative age complement",known.getSecurity(previous-.13),1);
        equal("002DDAB7 expired complement",known.getSecurity(previous+7.13),0);
        equal("002DDAB7 unordered age complement",known.getSecurity(std::numeric_limits<double>::quiet_NaN()),1);
    } else if (block==19) {
        auto* object=new plane_fixture::Object();
        auto* info=new plane_fixture::InformationView(object);
        info->setMobile(new plane_fixture::Mobile());
        input.mappingFlags=9; input.inputs[0]=7; input.inputs[3]=7;
        equal("002AA484..002AA40A",BoatControl::speedControl(bot,info,{0,1},0,0,nullptr,10,&input,1),true);
        equal("002AA340",input.inputs[0],0);
        equal("002AA4A0",input.inputs[3],0);
        input.inputs[3]=1;
        equal("002AA510..002AA53B",BoatControl::speedControl(bot,info,{1,0},0,0,nullptr,10,&input,1),true);
        equal("002AA5BB..002AA616",input.inputs[3],1);
        equal("002AA54F",input.inputs[0],0);
        equal("002AA261",object->released,2);
#endif
    }
    std::printf("AI tick fixture block %u: %u checks passed\n",block,checks);std::fflush(stdout);
}
int main(int argc,char** argv)
{
    // Content-free crash checks retain the same setup and child-process isolation.
    if (argc>1 && (argc!=3 || std::strcmp(argv[1],"--block")
        || (std::strcmp(argv[2],"1")&&std::strcmp(argv[2],"3")&&std::strcmp(argv[2],"4")
            &&std::strcmp(argv[2],"5")&&std::strcmp(argv[2],"6")&&std::strcmp(argv[2],"15")&&std::strcmp(argv[2],"16")
            &&std::strcmp(argv[2],"17")&&std::strcmp(argv[2],"18")&&std::strcmp(argv[2],"19")&&std::strcmp(argv[2],"20")
            &&std::strcmp(argv[2],"21")&&std::strcmp(argv[2],"22")&&std::strcmp(argv[2],"23")&&std::strcmp(argv[2],"24")
            &&std::strcmp(argv[2],"25")&&std::strcmp(argv[2],"26")&&std::strcmp(argv[2],"27")&&std::strcmp(argv[2],"28")
            &&std::strcmp(argv[2],"29")&&std::strcmp(argv[2],"30")&&std::strcmp(argv[2],"31")
            &&std::strcmp(argv[2],"32")&&std::strcmp(argv[2],"33")&&std::strcmp(argv[2],"34")
            &&std::strcmp(argv[2],"35")&&std::strcmp(argv[2],"36")&&std::strcmp(argv[2],"37")
            &&std::strcmp(argv[2],"38")&&std::strcmp(argv[2],"39")&&std::strcmp(argv[2],"40")
            &&std::strcmp(argv[2],"41")&&std::strcmp(argv[2],"42")&&std::strcmp(argv[2],"43")
            &&std::strcmp(argv[2],"44")&&std::strcmp(argv[2],"45")
            &&std::strcmp(argv[2],"46")&&std::strcmp(argv[2],"47")&&std::strcmp(argv[2],"48")
            &&std::strcmp(argv[2],"49")&&std::strcmp(argv[2],"50")&&std::strcmp(argv[2],"51")
            &&std::strcmp(argv[2],"52")&&std::strcmp(argv[2],"53")&&std::strcmp(argv[2],"54")
            &&std::strcmp(argv[2],"55")&&std::strcmp(argv[2],"56")&&std::strcmp(argv[2],"57")
            &&std::strcmp(argv[2],"58")&&std::strcmp(argv[2],"59")&&std::strcmp(argv[2],"60")
            &&std::strcmp(argv[2],"61")&&std::strcmp(argv[2],"62")&&std::strcmp(argv[2],"63")
            &&std::strcmp(argv[2],"64")&&std::strcmp(argv[2],"65")&&std::strcmp(argv[2],"66")
            &&std::strcmp(argv[2],"67")&&std::strcmp(argv[2],"68")&&std::strcmp(argv[2],"69")
            &&std::strcmp(argv[2],"70")&&std::strcmp(argv[2],"71")&&std::strcmp(argv[2],"72")
            &&std::strcmp(argv[2],"73")&&std::strcmp(argv[2],"74")&&std::strcmp(argv[2],"75")
            &&std::strcmp(argv[2],"76")&&std::strcmp(argv[2],"77")&&std::strcmp(argv[2],"78")
            &&std::strcmp(argv[2],"79")&&std::strcmp(argv[2],"80")&&std::strcmp(argv[2],"81")
            &&std::strcmp(argv[2],"82")&&std::strcmp(argv[2],"83")&&std::strcmp(argv[2],"84")
            &&std::strcmp(argv[2],"85")&&std::strcmp(argv[2],"86")&&std::strcmp(argv[2],"87")
            &&std::strcmp(argv[2],"88")&&std::strcmp(argv[2],"89")&&std::strcmp(argv[2],"90")
            &&std::strcmp(argv[2],"91")&&std::strcmp(argv[2],"92")&&std::strcmp(argv[2],"93")
            &&std::strcmp(argv[2],"94")&&std::strcmp(argv[2],"95")&&std::strcmp(argv[2],"96")&&std::strcmp(argv[2],"97")
            &&std::strcmp(argv[2],"98")&&std::strcmp(argv[2],"99")
            &&std::strcmp(argv[2],"100")&&std::strcmp(argv[2],"101")&&std::strcmp(argv[2],"102")&&std::strcmp(argv[2],"103")
            &&std::strcmp(argv[2],"104")&&std::strcmp(argv[2],"105")&&std::strcmp(argv[2],"106")&&std::strcmp(argv[2],"107")&&std::strcmp(argv[2],"108")
            &&std::strcmp(argv[2],"109")&&std::strcmp(argv[2],"110")))) {
        std::fputs("usage: bf2_ai_tick_fixture_check [--block 1|3|4|5|6|15..110]\n",stderr);
        return 2;
    }
    unsigned failed=0;
#if defined(__x86_64__)
    const unsigned blocks=111;
#else
    const unsigned blocks=15; // The two added numeric models require native binary80 long double.
    if (argc>1) {
        std::fputs("Selected AI tick fixture block requires native binary80 long double\n",stderr);
        return 77;
    }
#endif
    const unsigned selected=argc>1 ? static_cast<unsigned>(std::strtoul(argv[2],nullptr,10)) : 0;
    for (unsigned block=argc>1 ? selected : 0;block<(argc>1 ? selected+1 : blocks);++block) {
        const pid_t child=fork();
        if (child<0) { std::perror("AI tick fixture fork");++failed;continue; }
        if (!child) { run(block);std::_Exit(0); }
        int status=0;pid_t waited;
        do { waited=waitpid(child,&status,0); } while (waited<0&&errno==EINTR);
        if (waited!=child || !WIFEXITED(status) || WEXITSTATUS(status)) {
            std::fprintf(stderr,"AI tick fixture block %u failed (status 0x%x)\n",block,status);++failed;
        }
    }
    if (failed) return 1;
    std::puts(argc>1 ? "AI tick fixture: selected block passed"
                     : "AI tick fixtures: all independent blocks passed");
}
