// [TEMP] [CHOSEN, not recovered] Drive real sensing update gates with initialized equipment.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIBot/SensingAgentPatterns.h"
namespace retail_seam { namespace access {
RETAIL_MEMBER(SensingPrevious,SensingAgent,double,m_double112)
RETAIL_MEMBER(SensingNeedsPlan,SensingAgent,bool,m_flag140)
RETAIL_MEMBER(SensingPeriod,SensingAgent,float,m_currentPeriod)
RETAIL_MEMBER(SensingTimeWeights,SensingAgent,std::vector<float>,m_quadrantWeights)
RETAIL_MEMBER(SensingFireFocus,SensingAgent,std::vector<SensingAgent::FocusInformation>,m_fireFocus)
RETAIL_MEMBER(SensingNewFire,SensingAgent,bool,m_flag120)
RETAIL_MEMBER(SensingBookedFire,SensingAgent,bool,m_flag121)
RETAIL_MEMBER(SensingSenses,SensingAgent,BotSenses*,m_senses)
}}
namespace sensing_fixture {
struct PeriodReached {};
struct Bot : BotProbe {
    explicit Bot(io::PlayerInput& input):BotProbe(input) {}
    int side=1;
    int getSide() const override {return side;}
    bool isFireAllowed() override {throw PeriodReached{};}
};
struct Unit : squad_fixture_checks::Unit {
    IAISettings* after=nullptr;
    int getEquipmentType() const override {
        if(after)CommonSingletonServer::m_iaiSettings=after;
        return 0;
    }
};
struct Object : squad_fixture_checks::Object {
    Unit observedUnit;
    IAIObjectUnit* getUnit() const override {return const_cast<Unit*>(&observedUnit);}
    SoldierPose getSoldierPose() const override {return static_cast<SoldierPose>(0);}
};
struct Clock : Timer {
    mutable unsigned calls=0;
    double getGameTime() const override {++calls;return time;}
};
static bool reachesPermission(SensingAgent& agent)
{
    try {agent.update();}catch(const PeriodReached&){return true;}
    return false;
}
static void run(io::PlayerInput& input,InformationManager& registry,AISettings& settings)
{
    using namespace retail_seam::access;
    Clock clock;CommonSingletonServer::m_iBFTimer=&clock;
    Bot bot(input);bot.setManDown(false);Object object;
    auto* info=new squad_fixture_checks::InformationView(&object);
    object.handle=registry.getPool()->acquire(info);bot.equipment(object.handle);
    SCurve curve;
    info->setPhysical(new squad_fixture_checks::Physical(info));
    alignas(IPIUnit) unsigned char unitStorage[sizeof(IPIUnit)]={};
    clock.time=std::numeric_limits<double>::infinity();
    info->setUnit(new(unitStorage) IPIUnit(info));clock.time=0;
    auto* pattern=new SensingAgentNullPattern;
    settings.addSensingAgentPattern(0,pattern);
    auto* agent=new SensingAgent(&bot,1);
    agent->*member(SensingOverride{})=true;
    volatile double now=2,previous=-0x1.0000000000001p-52;double age;
    __asm__ volatile("fldl %1; fsubl %2; fstpl %0"
        :"=m"(age):"m"(now),"m"(previous):"st");
    equal("001BBE0A instruction double-rounded override age",age,2.);
    agent->*member(SensingOverrideTime{})=previous;clock.time=now;
    agent->update();
    equal("001BBE22 production stored override age retains override",agent->*member(SensingOverride{}),true);
    agent->*member(SensingOverride{})=false;
    agent->*member(SensingNeedsPlan{})=false;
    agent->*member(SensingPeriod{})=2;
    agent->*member(SensingPrevious{})=0x1.0000000000001p-53;
    equal("001BBE63 production stored elapsed reaches equal period",reachesPermission(*agent),true);
    agent->*member(SensingPrevious{})=std::numeric_limits<double>::quiet_NaN();
    equal("001BBED8 production unordered period reaches planning",reachesPermission(*agent),true);
    // Use the same pre-published storage as the fixture's settings constructor.
    alignas(AISettings) unsigned char settingsStorage[sizeof(AISettings)]={};
    auto* replacement=reinterpret_cast<AISettings*>(settingsStorage);
    CommonSingletonServer::m_iaiSettings=static_cast<IAISettings*>(replacement);
    CommonSingletonServer::m_iaiSettingsModifier=static_cast<IAISettingsModifier*>(replacement);
    new(replacement) AISettings;
    CommonSingletonServer::m_iaiSettings=static_cast<IAISettings*>(&settings);
    CommonSingletonServer::m_iaiSettingsModifier=static_cast<IAISettingsModifier*>(&settings);
    object.observedUnit.after=static_cast<IAISettings*>(replacement);clock.calls=0;
    equal("001BBDB0 production reloads settings after equipment callback",reachesPermission(*agent),false);
    equal("001BBDCF missing pattern returns before clock",clock.calls,0u);
    CommonSingletonServer::m_iaiSettings=static_cast<IAISettings*>(&settings);
}
static void urgency(io::PlayerInput& input,InformationManager& registry)
{
    using namespace retail_seam::access;
    Bot bot(input);Object object;
    auto* info=new squad_fixture_checks::InformationView(&object);
    object.handle=registry.getPool()->acquire(info);bot.equipment(object.handle);
    auto* agent=new SensingAgent(&bot,0);unsigned differences=0;
    for(unsigned i=0;i<4096;++i) {
        volatile float x=(i+1)*(.09f/4096),y=std::sqrt(.01f-x*x),limit=.01f;
        long double square;
        __asm__ volatile("flds %1; fmul %%st(0),%%st; flds %2; fmul %%st(0),%%st; faddp; fstpt %0"
            :"=m"(square):"m"(y),"m"(x):"st","st(1)");
        const bool proceeds=!(static_cast<long double>(limit)>square);
        volatile float oldSquare=x*x+y*y;
        differences+=proceeds!=(oldSquare>=limit);
        auto& weights=agent->*member(SensingTimeWeights{});
        for(float& w:weights)w=.13f;
        agent->setMoveDirection({x,y});Vec2 direction={17,19};
        agent->updateQuadTimeUrgencies(direction,false);
        equal("001BC227 production live move-square gate X",direction.x,proceeds?-x:17.f);
        equal("001BC227 production live move-square gate Y",direction.y,proceeds?-y:19.f);
        volatile float initial=.13f,step=.0125f;float expected=initial;
        if(proceeds)__asm__ volatile("flds %1; fadds %2; fstps %0"
            :"=m"(expected):"m"(initial),"m"(step):"st");
        for(float w:weights)equal("001BC322 production urgency store",w,expected);
    }
    equal("001BC227 corpus distinguishes rounded square",differences>0,true);
}
static __attribute__((noinline)) Vec3 average(const Vec3& p,unsigned count)
{
    const unsigned long long integer=count;Vec3 result;
    // FILD count; FLD1; FDIVP -> 1/count. Keep that reciprocal through XYZ stores.
    __asm__ volatile("fildll %1; fld1; .byte 0xde,0xf1; "
        "flds 0(%2); fmul %%st(1),%%st; fstps 0(%3); "
        "flds 4(%2); fmul %%st(1),%%st; "
        "flds 8(%2); fmul %%st(2),%%st; fxch %%st(1); fstps 4(%3); fstps 8(%3); fstp %%st(0)"
        :"=m"(result):"m"(integer),"r"(&p),"r"(&result),"m"(p)
        :"st","st(1)","st(2)","memory");
    return result;
}
static void quadrants()
{
    auto* agent=new SensingAgent(nullptr,0);SensingAgent::QuadrantWeights weights(8);
    const unsigned counts[]={3,7,11,0x1000001u,0x80000001u,0xfffffffeu,0,1};
    Vec3 expected[8];unsigned differences=0;
    for(unsigned i=0;i<8;++i){
        const Vec3 p={.13f+i*.00137f,.37f,.91f};
        weights[i].first=.13f;weights[i].second={p,counts[i]};
        expected[i]=counts[i]?average(p,counts[i]):p;
        if(counts[i]){volatile float inv=1.f/static_cast<float>(counts[i]);differences+=expected[i].x!=p.x*inv;}
    }
    agent->getQuadrantWeights(weights);
    for(unsigned i=0;i<8;++i){
        equal("001BCD20 production average X",weights[i].second.first.x,expected[i].x);
        equal("001BCD2F production average Y",weights[i].second.first.y,expected[i].y);
        equal("001BCD32 production average Z",weights[i].second.first.z,expected[i].z);
        equal("001BCD32 count preserved",weights[i].second.second,counts[i]);
        equal("001BCD32 weight preserved",weights[i].first,.13f);
    }
    equal("001BCD15 corpus distinguishes float reciprocal",differences>0,true);
}
struct FireClock : Timer {
    SensingAgent* agent=nullptr;BotSenses* replacement=nullptr;
    double getGameTime() const override {
        if(replacement)agent->*member(retail_seam::access::SensingSenses{})=replacement;
        return time;
    }
};
static void fire(io::PlayerInput& input,InformationManager& registry)
{
    using namespace retail_seam::access;
    FireClock clock;CommonSingletonServer::m_iBFTimer=&clock;
    Bot bot(input);cover_fixture::Object object;
    auto* info=new squad_fixture_checks::InformationView(&object);
    info->position={.13f,.37f,.91f};
    object.handle=registry.getPool()->acquire(info);
    auto* agent=new SensingAgent(&bot,0);float strengths[6]={};
    auto* shot=new FireObject({1,2,3},{4,5,6},strengths,true,0x1p-54,.37f);
    auto* original=agent->getSenses();original->getIncommingFire()->push_back({shot,object.handle});
    clock.time=5;agent->evaluateFireObjects();
    auto& focus=agent->*member(SensingFireFocus{});
    equal("001BC959 live age chooses recent weight",focus.at(0).weight,.7f);
    equal("001BC978 enemy position",focus[0].position.x,.13f);
    equal("001BC934 new fire flag",agent->*member(SensingNewFire{}),true);
    agent->*member(SensingNewFire{})=false;agent->evaluateFireObjects();
    equal("001BC932 booked fire does not set new flag",agent->*member(SensingNewFire{}),false);
    clock.time=std::numeric_limits<double>::quiet_NaN();agent->evaluateFireObjects();
    equal("001BC959 unordered age chooses default",focus.at(0).weight,.5f);
    bot.side=0;agent->evaluateFireObjects();
    equal("001BCA30 friendly weight",focus.at(0).weight,.5f);
    equal("001BCA41 friendly target",focus[0].position.x,4.f);
    clock.agent=agent;clock.replacement=new BotSenses(&bot);agent->evaluateFireObjects();
    equal("001BC878 list captured before clock",focus.size(),1u);
    agent->*member(SensingSenses{})=original;
}
static __attribute__((noinline)) float periodInstructions(unsigned draw,float low,float high)
{
    const unsigned long long integer=draw;volatile float scale=0x1p-32f;float result;
    __asm__ volatile("fildll %1; fmuls %4; flds %3; fsubs %2; fmulp; fadds %2; fstps %0"
        :"=m"(result):"m"(integer),"m"(low),"m"(high),"m"(scale):"st","st(1)");
    return result;
}
static void period(io::PlayerInput& input,InformationManager& registry)
{
    using namespace retail_seam::access;
    Clock clock;CommonSingletonServer::m_iBFTimer=&clock;
    Bot bot(input);Object object;auto* info=new squad_fixture_checks::InformationView(&object);
    object.handle=registry.getPool()->acquire(info);bot.equipment(object.handle);
    SCurve curve;
    info->setPhysical(new squad_fixture_checks::Physical(info));
    alignas(IPIUnit) unsigned char storage[sizeof(IPIUnit)]={};
    clock.time=std::numeric_limits<double>::infinity();info->setUnit(new(storage)IPIUnit(info));clock.time=0;
    auto* agent=new SensingAgent(&bot,0);
    SensingAgent::QuadrantInformation quad={};quad.quadrant=0;
    input.mappingFlags=0;unsigned differences=0;
    for(unsigned i=0;i<128;++i){
        // The exact draw lies just above a final binary32 midpoint; rounding
        // the draw first lands on the midpoint instead (ELF 001BE328).
        const unsigned draw=0x40000201u+i*1024u;formation_fixture::setDraw(draw);
        const Vec2 direction={0,0};agent->calculateCurrentPeriod(quad,info,direction);
        const float expected=periodInstructions(draw,1.5f,2.f);
        equal("001BE328 production live random period",agent->*member(SensingPeriod{}),expected);
        volatile float unit=static_cast<float>(draw)*0x1p-32f;
        differences+=expected!=.5f*unit+1.5f;
    }
    equal("001BE328 corpus distinguishes stored random draw",differences>0,true);
    formation_fixture::setDraw(66921831u);
    agent->calculateCurrentPeriod(quad,info,{std::numeric_limits<float>::quiet_NaN(),0});
    equal("001BE378 unordered direction reaches stationary soldier period",
        agent->*member(SensingPeriod{}),periodInstructions(66921831u,3.f,4.f));
}
struct PositionedObject : cover_fixture::Object {
    Vec3 position={0,0,0};
    const Vec3& getPosition() const override {return position;}
};
static void closeAndFront(io::PlayerInput& input,InformationManager& registry)
{
    Bot bot(input);cover_fixture::Object owner;PositionedObject target;
    auto* primary=new squad_fixture_checks::InformationView(&owner);
    owner.handle=registry.getPool()->acquire(primary);
    auto* other=new squad_fixture_checks::InformationView(&target);
    target.handle=registry.getPool()->acquire(other);
    primary->transform.m[12]=.13f;primary->transform.m[13]=.37f;primary->transform.m[14]=.91f;
    BotSenses senses(&bot);unsigned differences=0;
    const Vec3 origin={.13f,.37f,.91f};
    for(unsigned i=0;i<4096;++i){
        volatile float x=(i+1)*(.09f/4096);
        target.position={.13f+x,.37f,std::nextafter(200.91f,0.f)};
        const long double square=squad_fixture_checks::squareInstructions(target.position,origin);
        const bool expected=40000.L>square;
        equal("0019E0B4 production live distance gate",senses.isCloseAndInFront(primary,&target),expected);
        volatile float dx=target.position.x-origin.x,dy=target.position.y-origin.y,dz=target.position.z-origin.z;
        volatile float rounded=dx*dx+dy*dy+dz*dz;differences+=expected!=(rounded<40000.f);
    }
    equal("0019E0B4 corpus distinguishes float distance",differences>0,true);
    target.position={.13f,.37f,-.09f};
    equal("0019E0D7 target behind refuses",senses.isCloseAndInFront(primary,&target),false);
    target.position.x=std::numeric_limits<float>::quiet_NaN();
    equal("0019E0B8 unordered distance refuses",senses.isCloseAndInFront(primary,&target),false);
}
}
