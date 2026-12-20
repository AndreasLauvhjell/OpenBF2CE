// [TEMP] [CHOSEN, not recovered] Real squad and fire methods in the isolated bot setup.
#pragma once
#include "squad_collaborators.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/SquadManager.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/SquadMember.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/WPMoveTo.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotSenses.h"
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviour/BBFireUnarmed.h"
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviour/BBChange.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/CommunicationAgent.h"
#include "../../BF2/AI/AIDLL/AI/Main/BotManager.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/FireObject.h"
#include "../../BF2/AI/AIDLL/AI/AIStrategicEntity/AIStrategicArea.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/SquadFormation.h"
using SquadSides=std::vector<dice::hfe::ai::SquadCoordinator*>[2];
using ArtillerySides=dice::hfe::ai::SquadManager::SideBlock[2];
using RandomWords=unsigned int[dice::hfe::ai::AIRandom::kStateSize];
namespace retail_seam { namespace access {
RETAIL_MEMBER(ManagerSquads,SquadManager,SquadSides,m_Squads)
RETAIL_MEMBER(ManagerArtillery,SquadManager,ArtillerySides,m_artillery)
RETAIL_MEMBER(ArtilleryDuration,SquadManager,double,m_double156)
RETAIL_MEMBER(HornTime,CommunicationAgent,double,m_lastHornHonkTime)
RETAIL_MEMBER(RandomState,AIRandom,RandomWords,m_state)
RETAIL_MEMBER(RandomIndex,AIRandom,int,m_index)
}}
namespace retail_seam { namespace ai_tick {
extern unsigned booleanInputCalls;
void observeBooleanInput(dice::hfe::io::PlayerInput&);
}}
namespace squad_fixture_checks {
struct Game : FormationGame {
    Vec3 point={0,0,0};float radius=0x1.bb67aep+0f;
    int members=0;
    int getMaxNumberOfSquadMembers() const override { return members; }
    int getMaxNumberOfSquads() const override { return 1; }
    bool getControlPointInfo(unsigned int,Vec3& p,float& r,bool& active) const override
    { p=point;r=radius;active=true;return true; }
};
struct Pathfinding : navigation_fixture::Pathfinding {
    int getNumberOfMaps() const override { return 0; }
};
struct FlankPositionReached {};
struct Object : plane_fixture::Object {
    unsigned handle=0;Unit unit;
    bool stopAtInformation=false;
    IAIObject* getPrimaryObject() override { return this; }
    unsigned getInformation(int) override {
        if(stopAtInformation)throw FlankPositionReached{};
        return handle;
    }
    IAIObjectUnit* getUnit() const override { return const_cast<Unit*>(&unit); }
};
struct InformationView : plane_fixture::InformationView {
    explicit InformationView(IAIObject* object):plane_fixture::InformationView(object)
    { m_objectTypeFlags=1u<<ITSoldier; }
    void types(unsigned value) { m_objectTypeFlags=value; }
};
struct Physical : IPIPhysicalKnown {
    explicit Physical(Information* info):IPIPhysicalKnown(info) {}
    float getHealth() const override { return .37f; }
    int getStrengthType() override { return 0; }
};
struct World : GTSCombatArea {
    void getWorldPlayerIds(std::vector<int>& out) const override { out={0}; }
};
struct FireBot : BotProbe {
    explicit FireBot(io::PlayerInput& input):BotProbe(input) {}
    std::list<std::pair<FireObject*,unsigned int>> shots;
    std::list<std::pair<FireObject*,unsigned int>>* getIncommingFire() override { return &shots; }
};
__attribute__((noinline)) static long double squareInstructions(const Vec3& a,const Vec3& b)
{
    long double result;
    __asm__ volatile("flds 0(%1); fsubs 0(%2); fmul %%st(0); "
        "flds 4(%1); fsubs 4(%2); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; fstpt %0"
        :"=m"(result):"r"(&a),"r"(&b):"memory","st","st(1)");
    return result;
}
__attribute__((noinline)) static long double strengthInstructions(double now,double time,float decay,float strength)
{
    float age;long double result;
    __asm__ volatile("fldl %2; fsubl %3; fstps %0; flds %0; fmuls %4; fld1; faddp; fdivrs %5; fstpt %1"
        :"=&m"(age),"=m"(result):"m"(now),"m"(time),"m"(decay),"m"(strength):"st","st(1)");
    return result;
}
}
#include "scheduler_collaborators.h"
namespace squad_fixture_checks {
static void run(unsigned block,BotProbe* bot,Timer& timer,InformationManager& registry,AISettings& settings)
{
    using namespace retail_seam::access;
    // AIStrategicArea's constructor queries the map count (ELF 00335F02).
    Pathfinding path;IAIPathfinding::instance=&path;
    Game game;game.members=block==78?1:0;CommonSingletonServer::m_iaiGame=&game;
    auto* squads=new SquadManager;
    // The existing settings default disables BotManager preallocation; its player table
    // still contains all 256 initialized -1 mappings before any SquadMember is built.
    settings.setMaxNBots(-1);
    auto* bots=new BotManager;IBotManager::instance=bots;
    auto* coordinator=new SquadCoordinator(0,0);
    Player player;Players players;players.entries[0]=&player;
    CommonSingletonServer::m_iaiPlayerFactory=&players;
    auto* squadMember=new SquadMember(coordinator,&player,0,0,0);
    squadMember->m_request->m_handle=~0u;
    coordinator->m_squadMembers.push_back(squadMember);coordinator->m_squadLeaderIndex=0;
    auto& sides=squads->*member(ManagerSquads{});sides[0].push_back(coordinator);
    auto& artillery=squads->*member(ManagerArtillery{});
    for (auto& side:artillery) {
        side.incomingArtillery=false;side.m_artilleryStartTime=0;side.m_artilleryDelay=0;
        side.m_artilleryPosition={0,0,0};side.m_validFlee0=false;side.m_validFlee1=false;
        side.m_fleePos0={0,0,0};side.m_fleePos1={0,0,0};
    }
    if(block==79) {
        // Empty bot vectors use the established settings=-1 constructor path.
        // Compare the value passed by the real actionPathfinding, not its helper.
        SearchTimer clock;CommonSingletonServer::m_iBFTimer=&clock;
        SearchBudget path;IAIPathfinding::instance=&path;
        unsigned different=0;
        for(volatile double now:{.13,.37,-.91,0x1p-54})
            for(volatile double slice:{.13,.37,-.91,0x1.aaaaaaaaaaaabp-10}) {
                clock.time=now;volatile double fraction=.1,share=.9;
                double end,botEnd,expected;
                // 003DF825..003DF83B: same clock, two binary64 deadlines.
                // 003DF85F..003DF87B: live difference/product, one final store.
                __asm__ volatile("fldl %3; faddl %4; fstpl %0; "
                    "fldl %4; fmull %5; faddl %3; fstpl %1; "
                    "fldl %0; fsubl %1; fmull %6; fstpl %2"
                    :"=&m"(end),"=&m"(botEnd),"=m"(expected)
                    :"m"(now),"m"(slice),"m"(fraction),"m"(share):"st");
                const double suppliedSlice=slice;
                bots->actionPathfinding(suppliedSlice);
                equal("003DF87B production search budget",path.budget,expected);
                volatile double oldBot=now+slice*.1,oldEnd=now+slice,oldShare=(oldEnd-oldBot)*.9;
                different+=oldShare!=expected;
            }
        equal("003DF87B corpus distinguishes binary64 intermediates",different>0,true);
        equal("003DF87F each slice reaches search",path.calls,16u);
        return;
    }
    if (block==52) {
        volatile double previous=0x1p58,now=previous+64;
        squads->*member(ArtilleryDuration{})=60;
        artillery[0].incomingArtillery=true;artillery[0].m_artilleryStartTime=previous;
        squadMember->m_havePath=true;squads->updateArtilleryStatus(now);
        equal("001AED83 live expiry clears warning",artillery[0].incomingArtillery,false);
        equal("001AEDA5 expiry updates squad paths",squadMember->m_havePath,false);
        return;
    }
    auto* object=new Object;
    auto* info=new InformationView(object);object->handle=registry.getPool()->acquire(info);
    player.vehicle=object;bot->equipment(object->handle);
    if(block==77) {
        // SAI resizes its own bot vector directly; unlike the BotManager
        // allocation path above it needs a nonnegative empty-vector size.
        settings.setMaxNBots(0);
        BotBehaviourManager behaviours;
        SAI state(1,0,0,{0,0},{0,0});state.setPlayerIsCommander(true);
        Main main;main.state=&state;IAIMain::m_instance=&main;
        Orders orders;CommonSingletonServer::m_iBFSquad=&orders;
        squadMember->m_bot=bot;squadMember->m_positionValid=true;
        squadMember->m_position={0,0,0};squadMember->m_moved=false;
        coordinator->m_v28={0,0,0};coordinator->m_i40=4;
        coordinator->m_needOrderMessageTimer=0x1p57;
        volatile double now=0x1p57+32;
        // 001A3C3E..001A3C4B: now > previous+20 at extended width.
        // A binary64 deadline rounds up to now and suppresses the request.
        coordinator->updateNeedOrdersMessage(now);
        equal("001A3C72 production commander request",orders.requests,1u);
        equal("001A3A29 production timer restart",coordinator->m_needOrderMessageTimer,now);
        return;
    }
    if(block==78) {
        auto* area=new AIStrategicArea("fixture",0u,1.f);
        area->addFlankPosition({.13f,.37f,.91f},{.91f,.13f,.37f});
        coordinator->m_strategicAreaAssignment=area;coordinator->m_missionStatus=2;
        auto* slot=coordinator->m_formation->m_slots[0];
        slot->hasSquadMemberAssigned=true;slot->m_memberIndex=0;
        auto* random=AIRandom::m_instance;
        random->*member(RandomIndex{})=0;
        // Invert the four tempering XORs to obtain the exact draw used in
        // 001A4153..001A4165, one integer below .65f*2^32.
        unsigned state=2791728639u;
        const auto undoRight=[](unsigned value,unsigned shift){unsigned x=value;for(unsigned i=0;i<32;++i)x=value^(x>>shift);return x;};
        const auto undoLeft=[](unsigned value,unsigned shift,unsigned mask){unsigned x=value;for(unsigned i=0;i<32;++i)x=value^((x<<shift)&mask);return x;};
        state=undoRight(state,18);state=undoLeft(state,15,0xDB8B0000u);
        state=undoLeft(state,7,0x2B5B2500u);state=undoRight(state,11);
        (random->*member(RandomState{}))[0]=state;
        object->stopAtInformation=true;
        bool reached=false;
        try {coordinator->squadManeuverStaticFlank();}
        catch(const FlankPositionReached&) {reached=true;}
        // The collaborator stops at the first validity query, after production
        // has selected the live-random arm and copied the two flank positions.
        equal("001A4165 production live random branch",reached,true);
        equal("001A41C3 selected first flank",coordinator->m_positions[0].x,.13f);
        equal("001A41C3 selected second flank",coordinator->m_positions[1].z,.37f);
        return;
    }
    if (block==74) {
        // 001A696C..001A69AB compares the live (Y²+X²)+Z² sum.
        // Each call reaches SquadCoordinator::squadHasPosition, including its
        // production helper selection. A float sum disagrees within this corpus.
        unsigned different=0;
        for (unsigned i=0;i<4096;++i) {
            volatile float x=(i+1)*(.03f/4096),y=std::sqrt(.001f-x*x);
            coordinator->m_v108={x,y,0};
            const long double sum=squareInstructions(coordinator->m_v108,{0,0,0});
            const bool expected=!(sum<static_cast<long double>(.001f));
            equal("001A69AB production squad position",coordinator->squadHasPosition(),expected);
            volatile float xx=x*x,yy=y*y,oldSum=yy+xx;
            different+=expected!=!(oldSum<.001f);
        }
        equal("001A69AB corpus distinguishes float sum",different>0,true);
        coordinator->m_v108={std::numeric_limits<float>::quiet_NaN(),0,0};
        equal("001A69A9 unordered squad position",coordinator->squadHasPosition(),true);
        return;
    }
    if (block==75) {
        CommunicationAgent agent(bot);
        info->types(1u<<ITHasCarHorn);
        agent.*member(HornTime{})=0x1.fffffffffffffp-1;
        timer.time=3;
        auto* input=bot->getInput();input->setInputIsMapped(io::PIFire,true);
        retail_seam::ai_tick::observeBooleanInput(*input);input->inputs[io::PIFire]=.37f;
        // 001C5438 FSUB keeps 2+2^-53; 001C543F JA takes the release.
        // A binary64 subtraction ties at two and leaves .37f in the input.
        agent.shutOffHorn(info);
        equal("001C543F production horn expires",input->inputs[io::PIFire],0.f);
        equal("001C5458 production selects bool overload",retail_seam::ai_tick::booleanInputCalls,1u);
        timer.time=std::numeric_limits<double>::quiet_NaN();input->inputs[io::PIFire]=.91f;
        agent.shutOffHorn(info);
        equal("001C543F unordered horn refuses",input->inputs[io::PIFire],.91f);
        equal("001C5458 unordered makes no input call",retail_seam::ai_tick::booleanInputCalls,1u);
        return;
    }
    if (block==53) {
        info->position={.13f,.37f,.91f};player.side=1;
        volatile double previous=0x1p58,now=previous+64;
        timer.time=now;squads->setPlayerOnValidPosition(&player,false,previous);
        Vec2 position={7,8};
        equal("001B073E live camping deadline",squads->haveCampingHumans(2,position),true);
        equal("001B07C2 camping X",position.x,.13f);equal("001B07C4 camping Z",position.y,.91f);
        return;
    }
    if (block==54) {
        World world;CommonSingletonServer::m_iaiObjectEnvironment=&world;
        info->position={.13f,0,0};volatile float radius=.13f;
        equal("001B0980 live distance below stored radius square",squads->friendliesCloseTo({0,0,0},radius,1),true);
        return;
    }
    if (block==55) {
        artillery[0].incomingArtillery=true;timer.time=.13;
        const Vec3 position={0x1.3ffffap+5f,0x1.dffffep-6f,0};double age=-7;int side=-7;
        equal("001B0C0D live artillery distance",squads->isInArtilleryDangerZone(position,1,age,side),true);
        equal("001B0C2B artillery age",age,.13);equal("001B0C30 striking side",side,1);
        return;
    }
    if (block==56) {
        // No unit member is read: this path tests only presence before publishing position.
        // Use the initialized unit from the shared construction below rather than a sentinel.
    } else if (block==57) {
        WPMoveTo::GoalList a,b;a.push_back({{0,0,0},-1});
        b.push_back({{0x1.3ff0c4p+3f,0x1.8af9bcp-3f,0},-1});
        WPMoveTo current(0,.37f,2,a),candidate(0,.37f,2,b);
        equal("001B52A7 live waypoint separation",squadMember->isSameWaypointList(&current,&candidate),false);
        WPMoveTo unordered(.13f,std::numeric_limits<float>::quiet_NaN(),2,a);
        equal("001B9836 unordered step radius selects one",unordered.m_stepRadius,1.f);
        equal("001B983A goal radius",unordered.m_radius,.13f);
        equal("001B98DD copied goal",unordered.m_goals.size(),std::size_t(1));
        return;
    } else if (block==58 || block==59) {
        Pathfinding path;IAIPathfinding::instance=&path;
        auto* area=new AIStrategicArea("fixture",0u,1.f);
        area->m_index=7;
        area->m_status[0]=static_cast<StatusMap::Status>(1);
        coordinator->m_strategicAreaAssignment=area;coordinator->m_missionStatus=2;
        squadMember->m_positionValid=true;
        if (block==58) {
            squadMember->m_position={0x1.999998p-4f,0,0x1.99999ap-16f};
            equal("001B1E38 live XZ mission distance",squadMember->isCloseToNonOwnedTarget(7,.01f),true);
        } else {
            squadMember->m_position={0x1.6a09ep+1f,0x1.0f876cp-9f,0};
            equal("001B3937 live control-point distance",squadMember->isTakingFlag(),true);
        }
        return;
    } else if (block==60) {
        squadMember->m_position={.13f,0,0};squadMember->m_positionValid=true;
        volatile float stored=static_cast<float>(squareInstructions(squadMember->m_position,{0,0,0}));
        long double expected;
        __asm__ volatile("flds %1; fsqrt; fstpt %0":"=m"(expected):"m"(stored):"st");
        const auto distance=squads->getDistanceToClosestSquad({0,0,0},1);
        equal("001AFB99 live nearest-squad root",distance,expected);
        equal("001AFBA8 root has more than binary32 precision",distance!=static_cast<float>(distance),true);
        return;
    } else if (block==61 || block==62 || block==63) {
        // FireObject owns six strengths; all entries and times are supplied before use.
        float strengths[6]={.37f,.37f,.37f,.37f,.37f,.37f};
        if (block!=61) for (float& value:strengths) value=0;
        auto* senses=new BotSenses(bot);
        const unsigned count=block==62?13:1;
        const double shotTime=block==61?.1:0;
        for (unsigned i=0;i<count;++i)
            senses->getIncommingFire()->push_back({new FireObject({0,0,0},{0,0,1},strengths,true,shotTime,.37f),i+1});
        timer.time=block==61?.13:block==62?4.6153846:std::numeric_limits<double>::quiet_NaN();
        if (block==61) {
            volatile double now=timer.time,time=shotTime;volatile float decay=.37f,strength=.37f;
            const long double expected=strengthInstructions(now,time,decay,strength);
            equal("002D86FB live fire strength",senses->getIncommingFire()->front().first->getBattleStrength(0),expected);
            float total=0;volatile float weight=10;
            for (unsigned i=0;i<6;++i) {
                float next;
                __asm__ volatile("fldt %1; fmuls %2; fadds %3; fstps %0"
                    :"=m"(next):"m"(expected),"m"(weight),"m"(total):"st");
                total=next;
            }
            const double slice=now;senses->updateFireObjects(slice);
            equal("0019C5EF live weighted fire accumulation",senses->getIncommingFireTotalStrength(),total);
        } else {
            senses->updateFireObjects(timer.time);
            equal("0019C647 binary64 window/unordered recent arm",senses->getIncommingFire()->size(),std::size_t(count));
            double time=-7;
            equal("0019C79A unordered attacker age erases",senses->isAttacking(1,time),block==62);
            equal("0019C930 attacker timestamp",time,block==62?0.0:-1000.0);
        }
        return;
    }
    // The production IPIUnit constructor reads its pre-cache timestamp. Match the
    // initialized backing storage and future-clock refresh in knowledge_fixture.h.
    SCurve curve;auto* physical=new Physical(info);info->setPhysical(physical);
    alignas(IPIUnit) unsigned char unitStorage[sizeof(IPIUnit)]={};
    timer.time=std::numeric_limits<double>::infinity();
    auto* unit=new(unitStorage) IPIUnit(info);info->setUnit(unit);
    unit->getStrategicStrengths()[0]=unit->getStrategicStrengths()[1]=1;
    timer.time=.13;
    if (block==76) {
        settings.setMaxNBots(2);
        BBChange change(0,0,nullptr,nullptr,nullptr);
        info->types(1u<<ITGround);info->*member(InfoMobile{})=new plane_fixture::Mobile;
        timer.time=15;object->unit.possessionTime=0x1.0000000000001p-50;
        object->unit.hasPossessionTime=true;
        // 00202E72 FSUB rounds first at binary80, then 00202E7A stores
        // binary64 fifteen. Direct binary64 subtraction yields nextbelow(15)
        // and would return one at the ordered age test instead of .77f.
        equal("00202E7A production driver age",change.modifyForDriver(info,true),.77f);
    } else if (block==56) {
        squadMember->m_position={0,0,0};info->position={0x1.99859ap-4f,0x1.fff7aap-10f,0};
        squadMember->updateMemberPos();
        equal("001B1BC0 live moved-distance threshold",squadMember->m_moved,true);
        equal("001B1B67 position validity",squadMember->m_positionValid,true);
    } else if (block==64) {
        auto* second=new SquadCoordinator(0,1);second->m_squadMembers.push_back(squadMember);second->m_squadLeaderIndex=0;
        coordinator->m_v108=second->m_v108={.13f,0,0};sides[0].push_back(second);
        Pathfinding path;IAIPathfinding::instance=&path;
        auto* area=new AIStrategicArea("fixture",0u,1.f);area->m_index=7;int strength=-7;
        equal("001AFEB3 live second score below first float store",
            squads->getClosestAvailableSquad(area,{0,0,0},1,true,strength)==second,true);
        equal("001AFEC0 chosen strategic strength",strength,2);
    } else if (block==65) {
        Pathfinding path;IAIPathfinding::instance=&path;
        AIStrategicObjectManager objects;
        auto* area=new AIStrategicArea("fixture",0u,1.f);area->m_index=7;
        coordinator->m_strategicAreaAssignment=area;coordinator->m_missionStatus=2;
        info->*member(InfoMobile{})=new plane_fixture::Mobile;
        squadMember->m_positionValid=true;
        squadMember->m_position={0x1.dffffcp+4f,0x1.dffffep-7f,0};
        equal("001B5515 live formation distance below 900",squadMember->isAllowedInFormation(),false);
    } else if (block==66) {
        settings.setMaxNBots(static_cast<int>(bot->getBotId())+1);
        BotBehaviourManager behaviours;SAI state(1,0,0,{0,0},{0,0});Main main;main.state=&state;
        IAIMain::m_instance=&main;
        squadMember->m_bot=bot;squadMember->m_havePath=false;squadMember->m_position={0,0,0};
        squadMember->m_positionValid=true;
        coordinator->m_v28={0x1.6a09e6p+1f,0x1.6a09e6p-11f,0};
        coordinator->m_missionStatus=2;
        squadMember->moveWithoutFormation();
        equal("001B3FD7 live goal distance takes move path",main.reads,0u);
    } else if (block==67) {
        settings.setMaxNBots(2);
        FireBot firing(*bot->getInput());firing.equipment(object->handle);
        float strengths[6]={0,0,0,0,0,0};timer.time=std::numeric_limits<double>::quiet_NaN();
        firing.shots.push_back({new FireObject({0,0,0},{0,0,1},strengths,true,0,.37f),1});
        BBFireUnarmed behaviour(0,0);
        equal("0021492E unordered fire strength preserves strongest",behaviour.getIncomingFireUrgency(&firing),0.f);
    }
}
}
