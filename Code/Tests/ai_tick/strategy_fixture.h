// [TEMP] [CHOSEN, not recovered] Observe the real strategy transition's clock boundary.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIStrategic/Strategy.h"
namespace retail_seam { namespace access {
RETAIL_MEMBER(Strategies,SAI,std::vector<StrategyContainer>,m_strategies)
RETAIL_MEMBER(ActiveStrategy,SAI,StrategyContainer*,m_activeStrategy)
using StrategyStrengths=float[6];
RETAIL_MEMBER(FriendlyStrengths,SAI,StrategyStrengths,m_friendlyStrengths)
RETAIL_MEMBER(EnemyStrengths,SAI,StrategyStrengths,m_enemyStrengths)
RETAIL_MEMBER(FriendlyCounts,SAI,StrategyStrengths,m_friendlyCounts)
RETAIL_MEMBER(EnemyCounts,SAI,StrategyStrengths,m_enemyCounts)
}}
namespace strategy_fixture {
struct Clock : Timer {
    SAI* state=nullptr;StrategyContainer* selected=nullptr;StrategyContainer* replacement=nullptr;
    mutable int observed=-1;mutable unsigned calls=0;
    double getGameTime() const override {
        if(selected) {
            observed=selected->m_i0C;++calls;
            state->*member(retail_seam::access::ActiveStrategy{})=replacement;
        }
        return time;
    }
};
static void run(AISettings& settings)
{
    settings.setMaxNBots(0);BotBehaviourManager behaviours;
    Clock clock;CommonSingletonServer::m_iBFTimer=&clock;
    SAI state(1,0,0,{0,0},{0,0});AIStrategicObjectManager objects;
    auto& records=state.*member(retail_seam::access::Strategies{});
    records.push_back({0,0,0,0,nullptr});records.push_back({0,0,0,0,nullptr});
    auto selected=records.begin();clock.state=&state;clock.selected=&records[0];clock.replacement=&records[1];
    volatile double time=.13;clock.time=time;
    state.changeStrategy(selected);
    equal("003297D1 production clock precedes activation flag",clock.observed,0);
    equal("003297D4 production writes captured record",records[0].m_i0C,1);
    equal("003297DB production float start-time store",records[0].m_startTime,static_cast<float>(time));
    equal("003297C6 callback replacement remains active",state.*member(retail_seam::access::ActiveStrategy{})==&records[1],true);
    equal("003297D4 replacement record is untouched",records[1].m_i0C,0);
    state.*member(retail_seam::access::ActiveStrategy{})=&records[0];
    state.changeStrategy(selected);
    equal("00329641 active strategy returns before clock",clock.calls,1u);
}
static void states(AISettings& settings)
{
    struct Game : FormationGame {
        int getTickets(int side) const override {return side==1?13:17;}
        int getNumberOfControlPoints(int side) const override {return side==1?2:3;}
    } game;
    CommonSingletonServer::m_iaiGame=&game;
    settings.setMaxNBots(0);BotBehaviourManager behaviours;
    Timer clock;CommonSingletonServer::m_iBFTimer=&clock;
    SAI state(1,0,0,{0,0},{0,0});AIStrategicObjectManager objects;
    StrategyContainer active={0,0,-1.f,0,nullptr};
    state.*member(retail_seam::access::ActiveStrategy{})=&active;
    volatile double now=0x1p-24+0x1p-53;volatile float start=-1.f;float expected;
    __asm__ volatile("fldl %1; fsubs %2; fstps %0":"=m"(expected):"m"(now),"m"(start):"st");
    equal("0032CED3 instruction strategy age",expected,0x1.000002p0f);
    clock.time=now;float a[43]={},b[43]={};state.updateStates(a,b);
    equal("0032CED3 production live strategy age",a[16],expected);
    equal("0032C5EC production float game time",a[15],static_cast<float>(now));
    equal("0032C5F8 enemy game time",b[15],a[15]);
    equal("0032C626 enemy age",b[16],0.f);
    equal("0032C57A friendly tickets",a[13],13.f);
    equal("0032C592 enemy tickets",b[13],17.f);
}
struct DistributionBot : BotProbe {
    explicit DistributionBot(io::PlayerInput& input):BotProbe(input) {}
    IBotManager* replacement=nullptr;
    unsigned getCurrentEquipment() const override {
        if(replacement)IBotManager::instance=replacement;
        return BotMain::getCurrentEquipment();
    }
};
struct DistributionBots : BotManager {
    Bot* bot=nullptr;mutable unsigned calls=0;
    Bot* getBotFromId(unsigned) const override {++calls;return bot;}
};
static void distribution(Timer& clock,InformationManager& registry,AISettings& settings,io::PlayerInput& input)
{
    settings.setMaxNBots(-1);auto* first=new DistributionBots;auto* replacement=new DistributionBots;
    settings.setMaxNBots(0);BotBehaviourManager behaviours;
    SAI state(1,0,0,{0,0},{0,0});AIStrategicObjectManager objects;StrategicFixture object;
    objects.addStrategicObject(&object);
    DistributionBot bot(input);first->bot=&bot;replacement->bot=&bot;bot.replacement=replacement;
    cover_fixture::Object owner;auto* info=new squad_fixture_checks::InformationView(&owner);
    owner.handle=registry.getPool()->acquire(info);bot.equipment(owner.handle);
    for(unsigned i=0;i<6;++i)owner.unit.strengths[i]=.13f+i*.1f;
    SCurve curve;
    info->setPhysical(new squad_fixture_checks::Physical(info));
    alignas(IPIUnit) unsigned char storage[sizeof(IPIUnit)]={};
    clock.time=std::numeric_limits<double>::infinity();info->setUnit(new(storage)IPIUnit(info));clock.time=0;
    object.getAvailableAttackers(1).insert(0);object.getAvailableDefenders(1).insert(0);
    object.getAssignedUnits(1).insert(0);object.getPresentUnits(1).insert(0);
    for(bool attack:{false,true}){
        object.setAttack(attack,1);first->calls=0;replacement->calls=0;
        IBotManager::instance=first;state.updateDistribution();
        equal("00329EB0 production captured bot manager across four traversals",first->calls,4u);
        equal("0032A0D6/216/423/575 replacement manager is not used",replacement->calls,0u);
    }
}
struct Resources : SAI {
    Resources():SAI(1,0,0,{0,0},{0,0}) {}
    unsigned releases=0;int releasedObject=-1;
    // Only the category's release decision is selected here. The downstream
    // production release is a frontier; this collaborator has no resources.
    int releaseSquadsFromObject(int object,int side) override {
        if(side!=1)std::abort();++releases;releasedObject=object;return 0;
    }
};
struct Defence : StrategicFixture {
    float need=1;unsigned feeds=0;
    float calculateDefenseNeed(int side) override {if(side!=1)std::abort();return need;}
    int collectAdditionalSquadResources(int count,int side,ISAI*) override {
        if(count!=1 || side!=1)std::abort();++feeds;return 0;
    }
};
static void defence(AISettings& settings)
{
    settings.setMaxNBots(0);BotBehaviourManager behaviours;
    Resources state;squad_fixture_checks::Main main;main.state=&state;IAIMain::m_instance=&main;
    AIStrategicObjectManager objects;Defence areas[3];
    for(auto& area:areas) {
        area.m_resourceNeed[0]=1;area.m_assignedSquadStrength[0]=0;
        objects.addStrategicObject(&area);
    }
    Strategy strategy("fixture");strategy.setNumberOfDefences(1);
    StrategyContainer active={0,0,0,0,&strategy};
    state.*member(retail_seam::access::ActiveStrategy{})=&active;
    const std::vector<AIStrategicObject*> input={&areas[0],&areas[1],&areas[2]};
    unsigned different=0;
    for(unsigned i=0;i<128;++i) {
        volatile float threshold=.13f+i*.0137f,scale=.9f;float candidate;unsigned char drop;
        __asm__ volatile("flds %2; fmuls %3; fstps %0; flds %2; fmuls %3; "
            "flds %0; fxch; fucomip %%st(1); fstp %%st; seta %1"
            :"=&m"(candidate),"=qm"(drop):"m"(threshold),"m"(scale):"cc","st","st(1)");
        areas[0].need=threshold+1;areas[1].need=threshold;areas[2].need=candidate;
        for(auto& area:areas){area.setAttack(false,1);area.feeds=0;}
        state.releases=0;state.releasedObject=-1;
        state.categoryDistributeDefence(input);
        equal("0032B68F production live defence cutoff",state.releases,static_cast<unsigned>(drop));
        equal("0032B629 production releases cutoff object",state.releasedObject,drop ? areas[2].getIndex():-1);
        equal("0032B457 production feeds strongest defence",areas[0].feeds,1u);
        different+=drop;
    }
    equal("0032B68F corpus distinguishes float cutoff",different>0,true);
}
struct EmptyEnvironment : cover_fixture::Environment {
    mutable unsigned calls=0;
    void getAllInformation(std::vector<unsigned>& out,int side,bool filter,
        IAIInformationGridPredicate* keep,IAIInformationGridPredicate* cull) override {
        if(side!=1 || !filter || !keep || cull)std::abort();++calls;out.clear();
    }
};
static void strengths(AISettings& settings)
{
    settings.setMaxNBots(0);BotBehaviourManager behaviours;SAI state(1,0,0,{0,0},{0,0});
    alignas(EmptyEnvironment) unsigned char storage[sizeof(EmptyEnvironment)]={};
    AISingletonServer::m_iaiInformationEnvironment=reinterpret_cast<EmptyEnvironment*>(storage);
    auto* environment=new(storage) EmptyEnvironment;
    using namespace retail_seam::access;
    float* arrays[]={state.*member(FriendlyStrengths{}),state.*member(FriendlyCounts{}),
        state.*member(EnemyStrengths{}),state.*member(EnemyCounts{})};
    const float values[]={.13f,.001f,std::nextafter(.001f,1.f),-.37f,0.f,std::numeric_limits<float>::quiet_NaN()};
    for(unsigned a=0;a<4;++a)for(unsigned i=0;i<6;++i)arrays[a][i]=values[(i+a)%6];
    state.updateStrengths();
    for(unsigned a=0;a<4;++a)for(unsigned i=0;i<6;++i) {
        const float value=values[(i+a)%6];
        equal("0032ED21..0032ED4A ordered strategic decay",arrays[a][i],value>.001f ? value*.5f:value);
    }
    equal("0032EBCD production information query",environment->calls,1u);
}
}
