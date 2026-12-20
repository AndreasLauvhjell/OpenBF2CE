// [TEMP] [CHOSEN, not recovered] Observe real squad random candidates before terrain sampling.
#pragma once
#include "terrain_fixture.h"
namespace squad_geometry_fixture {
struct CandidateReached {};
struct Terrain : TickTerrain {
    mutable float x=0,z=0;
    float getTerrainAltitude(float a,float b) const override {x=a;z=b;throw CandidateReached{};}
};
struct Path : squad_fixture_checks::Pathfinding {
    bool stop=false;
    bool getPolygon(const Vec3&,int,unsigned& polygon,unsigned& island,int) const override {
        if(stop)throw CandidateReached{};
        polygon=~0u;island=~0u;return false;
    }
};
struct MovingObject : cover_fixture::Object {
    struct Mobile : cover_fixture::MobileObject {
        float getMaxSpeed() const override {return .37f;}
    } movement;
    IAIObjectMobile* getMobile() const override {return const_cast<Mobile*>(&movement);}
};
static void maneuver(AISettings& settings)
{
    using namespace squad_fixture_checks;
    struct Flat : TickTerrain {
        float height=.00037f;
        float getTerrainAltitude(float,float) const override {return height;}
    } terrain;
    Path path;IAIPathfinding::instance=&path;
    Game game;game.members=0;CommonSingletonServer::m_iaiGame=&game;
    CommonSingletonServer::m_iaiTerrain=&terrain;
    settings.setMaxNBots(-1);auto* bots=new BotManager;IBotManager::instance=bots;
    auto* squad=new SquadCoordinator(0,0);auto* area=new AIStrategicArea("fixture",0u,1.f);
    area->m_status[0]=static_cast<StatusMap::Status>(1);
    squad->m_missionStatus=2;squad->m_strategicAreaAssignment=area;squad->m_b56=true;squad->m_v108={0,0,0};
    for(const Vec3 target:{Vec3{50,17,.00013f},Vec3{std::sqrt(30000.f),17,0},
        Vec3{100,17,.13f},Vec3{std::numeric_limits<float>::quiet_NaN(),17,0}}){
        squad->m_v28=target;squad->m_i148=1;squad->m_b156=true;squad->m_b157=true;
        const long double square=squareInstructions({target.x,terrain.height,target.z},{0,0,0});
        const int expected=30000.L>square && square>2500.L?2:0;
        equal("001A57CF/DB production live maneuver gates",squad->chooseSquadManeuver(),expected);
        equal("001A5812 flank initialization flag",squad->m_b156,expected!=2);
        equal("001A5819 second flank initialization flag",squad->m_b157,expected!=2);
    }
}
static __attribute__((noinline)) float candidate(unsigned draw,float centre,float radius)
{
    const unsigned long long integer=draw;volatile float scale=0x1p-32f;float low,result;
    __asm__ volatile("flds %3; fsubs %4; fstps %0; fildll %2; fmuls %5; "
        "fadd %%st(0),%%st; fmuls %4; fadds %0; fstps %1"
        :"=&m"(low),"=m"(result):"m"(integer),"m"(centre),"m"(radius),"m"(scale):"st");
    return result;
}
static void run(unsigned block,Timer& timer,InformationManager& registry,AISettings& settings,BotProbe* bot)
{
    using namespace squad_fixture_checks;
    Game game;game.members=block==105?1:0;CommonSingletonServer::m_iaiGame=&game;
    settings.setMaxNBots(-1);auto* bots=new BotManager;IBotManager::instance=bots;
    auto* squad=new SquadCoordinator(0,0);Player player;Players players;players.entries[0]=&player;
    CommonSingletonServer::m_iaiPlayerFactory=&players;
    auto* entry=new SquadMember(squad,&player,0,0,0);entry->m_request->m_handle=~0u;
    Path path;IAIPathfinding::instance=&path;Terrain terrain;CommonSingletonServer::m_iaiTerrain=&terrain;
    MovingObject object;auto* info=new InformationView(&object);
    object.handle=registry.getPool()->acquire(info);player.vehicle=&object;
    info->*member(retail_seam::access::InfoMobile{})=new cover_fixture::Mobile(info);
    SCurve curve;
    info->setPhysical(new Physical(info));
    alignas(IPIUnit) unsigned char storage[sizeof(IPIUnit)]={};
    timer.time=std::numeric_limits<double>::infinity();info->setUnit(new(storage)IPIUnit(info));timer.time=0;
    if(block==105){
        squad->m_squadMembers.push_back(entry);squad->m_squadLeaderIndex=0;
        auto* formation=squad->m_formation;formation->m_slots[0]->m_memberIndex=0;
        formation->m_slots[0]->hasSquadMemberAssigned=true;formation->m_forward={0,1};
        entry->m_positionValid=true;entry->m_position={0,0,0};entry->m_bot=nullptr;
        unsigned different=0;
        for(unsigned i=0;i<128;++i){
            squad->m_v108={.13f+i*.00137f,.37f,.91f};
            const long double square=squad_fixture_checks::squareInstructions(squad->m_v108,entry->m_position);
            volatile float stored=square,speed=.37f;float expected;
            __asm__ volatile("flds %1; fdivs %2; fstps %0":"=m"(expected):"m"(stored),"m"(speed):"st");
            entry->moveWithFormation();
            equal("001B3C27 production stored-square arrival",entry->m_estimatedArrival,expected);
            volatile float x=squad->m_v108.x,y=.37f,z=.91f;
            volatile float oldSquare=y*y+x*x+z*z;different+=stored!=oldSquare;
        }
        equal("001B3BC3 corpus distinguishes stored square",different>0,true);
        entry->m_bot=bot;entry->m_havePath=false;entry->m_flag30=true;
        squad->m_missionStatus=2;squad->m_strategicAreaAssignment=nullptr;
        formation->m_b36=true;formation->m_b84=false;path.stop=true;
        for(const Vec3 goal: {Vec3{.13f,.37f,.91f},Vec3{10,0,0},Vec3{std::numeric_limits<float>::quiet_NaN(),0,0}}){
            squad->m_v28=goal;entry->m_havePath=false;bool reached=false;
            try{entry->moveWithFormation();}catch(const CandidateReached&){reached=true;}
            equal("001B3DD2 production goal gate selects near only",reached,8.L>squad_fixture_checks::squareInstructions(goal,{0,0,0}));
        }
        path.stop=false;entry->m_bot=bot;entry->m_havePath=true;entry->m_flag30=false;
        squad->m_v108={std::numeric_limits<float>::quiet_NaN(),.37f,.91f};
        squad->m_missionStatus=2;formation->m_b36=true;
        squad->m_v28={std::numeric_limits<float>::quiet_NaN(),0,0};
        // The unordered goal then refuses movement after the arrival decision.
        entry->moveWithFormation();
        equal("001B3C3F unordered arrival marks slot",entry->m_flag30,true);
        equal("001B3E06 unordered arrival clears path",entry->m_havePath,false);
        return;
    }
    unsigned differences=0;
    for(unsigned i=0;i<128;++i){
        formation_fixture::setDraw(0x80000001u);AIRandom copied=*AIRandom::m_instance;
        const unsigned xDraw=copied.next(),zDraw=copied.next();
        volatile float radius=.13f+i*.00137f;Vec3 point={0,.37f,0};bool reached=false;
        try{squad->getRandomValidPosition(entry,point,radius);}catch(const CandidateReached&){reached=true;}
        equal("001A7B25 production terrain boundary reached",reached,true);
        const float expectedX=candidate(xDraw,0,radius),expectedZ=candidate(zDraw,0,radius);
        equal("001A7A9F production candidate X",terrain.x,expectedX);
        equal("001A7B17 production candidate Z",terrain.z,expectedZ);
        volatile double product=static_cast<double>(xDraw)*0x1p-32*2.*radius;
        volatile float low=-radius;differences+=expectedX!=static_cast<float>(product+low);
    }
    equal("001A7A9F corpus distinguishes binary64 cancellation",differences>0,true);
}
}
