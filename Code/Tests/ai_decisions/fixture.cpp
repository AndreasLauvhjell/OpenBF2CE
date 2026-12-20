// [TEMP] [CHOSEN, not recovered] Real AI bodies with owned objects and a scripted clock.
// Every block runs in a fresh child. _Exit deliberately excludes teardown from these checks.
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMain.h"
#include "../ai_numeric_equal.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMemory.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotNavigation.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/CommunicationAgent.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/SensingAgent.h"
#include "../../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../BF2/AI/AIDLL/AI/Main/InformationManager.h"
#include "../../BF2/AI/AIDLL/AI/Main/AISettings.h"
#include "../../BF2/AI/AIDLL/AI/Main/AIRandom.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/CarControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/TankControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/ControlFunctions.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryTankTurnTo.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryInfanteryMoveTo.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryInfanteryMoveToObject.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryPlaneMoveTo.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/AI/AIInterface/Module/BFConsole.h"
#include "../../BF2/IO/Input/PlayerInput.h"
#include "../retail_seams/member_access.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <cmath>
#include <new>
#include <type_traits>
#include <functional>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::ai;
// Imported engine interface constructors are the test's registry boundary. These are never
// compiled into a game image. The test publishes its typed objects directly into the roster.
namespace dice { namespace hfe { namespace ai {
IBFTimer::IBFTimer() {} IBFTimer::~IBFTimer() {}
IBFModuleCourier::IBFModuleCourier() {} IBFModuleCourier::~IBFModuleCourier() {}
}}}
static unsigned checks;
static void require(bool value) { ++checks; if(!value) { std::fprintf(stderr,"AI fixture assertion %u\n",checks); std::abort(); } }
struct Timer : IBFTimer {
    double now=0; mutable unsigned reads=0;
    std::function<void()> beforeRead;
    double getGameTime() const override { ++reads; if(beforeRead) beforeRead(); return now; }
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
namespace retail_seam { namespace access {
RETAIL_MEMBER(MoveValue,BotMain,float,m_moveInclination)
RETAIL_MEMBER(MoveDelta,BotMain,float,m_moveInclinationDelta)
RETAIL_MEMBER(PoseTime,BotMain,double,m_soldierPoseAlteredTime)
RETAIL_MEMBER(BasicWeights,BotMain,float*,m_basicWeights)
RETAIL_MEMBER(VehicleWeights,BotMain,float*,m_ptr72)
RETAIL_MEMBER(OrderWeights,BotMain,float*,m_currentOrders)
RETAIL_MEMBER(Urgencies,BotMain,float*,m_behaviourUrgencies)
RETAIL_MEMBER(TakingOrders,BotMain,bool,m_takingOrders)
RETAIL_MEMBER(NavActive,BotNavigation,double,m_double244)
RETAIL_MEMBER(SenseTime,SensingAgent,double,m_double124)
RETAIL_MEMBER(SenseRefusal,SensingAgent,bool,m_flag132)
RETAIL_MEMBER(SendTimes,CommunicationAgent,std::vector<double>,m_lastSentTime)
RETAIL_MEMBER(ReceivePeriods,CommunicationAgent,std::vector<float>,m_maxSendPeriod)
using Inboxes=std::vector<std::list<AIRadioMessageInfo>>;
RETAIL_MEMBER(ReceiveInboxes,CommunicationAgent,Inboxes,m_receivedMessages)
RETAIL_MEMBER(ReceiveLifetime,CommunicationAgent,std::vector<float>,m_receiveTimeToLive)
}} using namespace retail_seam::access;
#if defined(__x86_64__)
#include "knowledge_fixture.h"
#endif
static void run(unsigned block)
{
    Timer timer; Courier courier;
    CommonSingletonServer::m_iBFTimer=&timer;
    CommonSingletonServer::m_iBFModuleCourier=&courier;
    // Pre-publish the exact storage to bypass only registry publication during construction,
    // as in the information fixtures. The first use follows completion of the real constructor.
    std::aligned_storage<sizeof(AISettings),alignof(AISettings)>::type settingsStorage;
    AISettings* settings=reinterpret_cast<AISettings*>(&settingsStorage);
    CommonSingletonServer::m_iaiSettings=static_cast<IAISettings*>(settings);
    CommonSingletonServer::m_iaiSettingsModifier=static_cast<IAISettingsModifier*>(settings);
    new(settings) AISettings();
    InformationManager manager; informationManager=&manager;
    AIRandom random; random.init();
#if defined(__x86_64__)
    if(block>=11) { knowledge_fixture::run(block-11,timer,*settings); }
    else
#endif
    if(block<2) {
        io::PlayerInput input; input.mappingFlags=~0ULL;
        for(float& v:input.inputs) v=.25f;
        // ELF 002AB5F0 / 002D1010: minimum brake .4, look release, untouched input 6.
        const int result=block==0 ? CarControl::resetControls(nullptr,&input,true,true,true,.2f)
                                  : TankControl::resetControls(nullptr,&input,true,true,true,.2f);
        require(result==1 && input.inputs[3]==-.4f && input.inputs[4]==0 && input.inputs[6]==.25f);
        const float nan=std::numeric_limits<float>::quiet_NaN();
        if(block==0) CarControl::resetControls(nullptr,&input,true,false,false,nan);
        else TankControl::resetControls(nullptr,&input,true,false,false,nan);
        require(input.inputs[3]==0);
    } else if(block==2) {
        BotNavigation* nav=new BotNavigation(nullptr);
        nav->*member(NavActive{})=0; timer.now=2.9; require(nav->isActive());
        timer.now=3; require(!nav->isActive());
        nav->setGrenadeWarning({1,2,3},1,false); Vec3 position; double left;
        require(nav->getGrenadeWarning(position,left) && left>0 && position.z==3);
        timer.now=4; require(!nav->getGrenadeWarning(position,left)); nav->clearProgress();
    } else if(block==3) {
        SensingAgent* sense=new SensingAgent(nullptr,0);
        timer.now=7; sense->setOverride(true); require(sense->*member(SenseTime{})==7);
        sense->*member(SenseRefusal{})=true; timer.now=9; sense->setOverride(false);
        require(sense->*member(SenseTime{})==7);
    } else if(block==4 || block==5) {
        BotMain* bot=new BotMain(nullptr,1,nullptr,0,0,nullptr,new BotMemory(),nullptr,1,nullptr,nullptr);
        if(block==4) {
            bot->*member(MoveValue{})=std::numeric_limits<float>::quiet_NaN();
            bot->*member(MoveDelta{})=1; bot->stepMoveInclination();
            require(bot->getMoveInclination()==.2f);
            bot->*member(PoseTime{})=0; timer.now=.5; require(bot->botInPoseTransition());
            timer.now=.8; require(!bot->botInPoseTransition());
            timer.now=std::numeric_limits<double>::quiet_NaN();
            bot->requestSoldierPose(2,false); require(bot->getRequestedSolderPose()==1);
            timer.now=.8;
            bot->placeC4(0,{1,2,3},nullptr); require(bot->isC4Placed());
            timer.now=241; bot->updateC4(); require(!bot->isC4Placed());
            // ELF 0018A2FF..0018A313: all products live through the final urgency store.
            float basic[]={.3f}, vehicle[]={.7f}, orders[]={.9f}, shared[]={.6f}, urgency[]={0};
            bot->*member(BasicWeights{})=basic; bot->*member(VehicleWeights{})=vehicle;
            bot->*member(OrderWeights{})=orders; bot->*member(Urgencies{})=urgency;
            bot->*member(TakingOrders{})=true;
            BotMain::setNBehaviours(1); BotMain::setBasicWeights(shared);
            bot->calculateMods(); float expected;
#if defined(__x86_64__)
            __asm__ volatile("flds %1; fmuls %2; fmuls %3; fmuls %4; fstps %0"
                :"=m"(expected):"m"(orders[0]),"m"(basic[0]),"m"(shared[0]),"m"(vehicle[0]):"st");
            require(ai_fixture::sameNumber(urgency[0],expected));
#endif
        } else {
            // ELF 002B7DA0 / 002B8530 / 002C0E65: missing equipment fails visibly in flags.
            bool ok=true,done=false; EntryInfanteryMoveTo first;
            require(first.execute(nullptr,bot,ok,done) && !ok && done);
            ok=true;done=false; EntryInfanteryMoveToObject second;
            require(second.execute(nullptr,bot,ok,done) && !ok && done);
            ok=true;done=false; EntryPlaneMoveTo plane;
            require(plane.execute(nullptr,bot,ok,done) && !ok && done);
        }
#if defined(__x86_64__)
    } else if(block==9) {
        // ELF 001C42D9..001C4470: unordered send block proceeds; both sums store binary64.
        CommunicationAgent agent(nullptr);
        const auto type=static_cast<AIRadioMessageType>(0);
        timer.now=.1;
        (agent.*member(SendTimes{}))[0]=std::numeric_limits<double>::quiet_NaN();
        (agent.*member(ReceivePeriods{}))[0]=.07f;
        agent.enqueueRadioMessage(type,static_cast<AIRadioChannelType>(0),3,.03f,7);
        CommunicationAgent::CAPrioMessage message={};
        require(agent.peekRadioMessage(message));
        double expected;
        const float delay=.03f, period=.07f;
        __asm__ volatile("fldl %1; fadds %2; fstpl %0" : "=m"(expected) : "m"(timer.now),"m"(delay) : "st");
        require(ai_fixture::sameNumber(message.m_sendTime,expected) && message.m_receiverPlayerId==7);
        require(message.m_sendTime!=static_cast<float>(message.m_sendTime));
        __asm__ volatile("fldl %1; fadds %2; fstpl %0" : "=m"(expected) : "m"(timer.now),"m"(period) : "st");
        require(ai_fixture::sameNumber((agent.*member(SendTimes{}))[0],expected));
        agent.enqueueRadioMessage(type,static_cast<AIRadioChannelType>(0),8,1,9);
        require(agent.dequeueRadioMessage(message) && !agent.peekRadioMessage(message));
    } else if(block==10) {
        // ELF 001C4525 reads the type after the timer callback. Opposite-list erasure
        // drops the matching sender and every following node, then appends to the new type.
        CommunicationAgent agent(nullptr);
        auto& inboxes=agent.*member(ReceiveInboxes{});
        for(int sender:{1,2,3}) { AIRadioMessageInfo info; info.m_senderPlayerId=sender; inboxes[0].push_back(info); }
        AIRadioMessageSettings settings={};
        settings.m_modifier=.37f;
        int type=0; std::memcpy(settings.m_opaque0,&type,sizeof(type));
        timer.now=.1;
        timer.beforeRead=[&] { const int changed=1; std::memcpy(settings.m_opaque0,&changed,sizeof(changed)); };
        agent.receiveRadioMessage(settings,2,true);
        timer.beforeRead=nullptr;
        require(inboxes[0].size()==1 && inboxes[0].front().m_senderPlayerId==1);
        require(inboxes[1].size()==1 && inboxes[1].front().m_time==.1);
        require(inboxes[1].front().m_time!=static_cast<float>(inboxes[1].front().m_time));
        require(inboxes[1].front().m_modifier==.37f && inboxes[1].front().m_flag17);
        auto& message=inboxes[1].front(); message.m_flag16=true;
        timer.now=.2; bool sawOldFlag=false;
        timer.beforeRead=[&] { sawOldFlag=message.m_flag16; };
        settings.m_modifier=.21f;
        agent.receiveRadioMessage(settings,2,false);
        require(sawOldFlag && !message.m_flag16 && message.m_time==.2 && message.m_modifier==.21f);
        require(message.m_flag17);
#endif
    } else if(block==6) {
        // ELF 002C65E0: relative corners on the back half-plane retain score -1.
        EntryTankTurnTo turn; Vec2 result;
        turn.getCentreOfFacingSide({0,0},{-1,-1},{1,1},{0,1},result);
        require(result.x==0 && result.y==-1);
    } else if(block==7) {
        CommunicationAgent agent(nullptr); auto type=static_cast<AIRadioMessageType>(0);
        (agent.*member(SendTimes{}))[0]=2; timer.now=1; require(agent.getSentMessage(type));
        timer.now=2; require(!agent.getSentMessage(type));
        CommunicationAgent::CAPrioMessage message={}; message.m_type=type; message.m_sendTime=3;
        require(agent.waitWithSendingMessage(message,2));
        message.m_sendTime=0; require(!agent.waitWithSendingMessage(message,2));
        AIRadioMessageInfo received; received.m_int20=0; received.m_time=1;
        auto& inbox=(agent.*member(ReceiveInboxes{}))[0]; inbox.push_back(received);
        (agent.*member(ReceiveLifetime{}))[0]=std::ldexp(1.0f,-55);
        // ELF 001C4E92..001C4E98: 1 + 2^-55 remains live above the binary64 value 1.
        agent.clearOutOldMessages(1); require(inbox.size()==1);
        (agent.*member(ReceivePeriods{}))[0]=1;
        inbox.front().m_time=std::numeric_limits<double>::quiet_NaN();
        require(!agent.waitWithSendingMessage(message,2));
        // ELF 001C4946..001C494C: even two unordered timestamps do not match.
        const AIRadioMessageInfo unordered(inbox.front());
        require(!agent.confirmReceivedMessage(unordered));
        agent.clearOutOldMessages(2); require(inbox.empty());
        inbox.push_back(received);
        require(agent.confirmReceivedMessage(received) && !agent.confirmReceivedMessage(received));
    } else if(block==8) {
        // ELF 002B136F/002B1413: unordered interval rejection; output remains untouched.
        const float nan=std::numeric_limits<float>::quiet_NaN();
        Vec2 a={nan,0},b={1,1},c={-1,0},d={1,0},first={71,72},second={73,74}; bool segment=true;
        require(!getLineIntersections(a,b,c,d,first,second,segment,1,0));
        require(first.x==71 && second.x==73 && segment);
        a={0,0}; d={nan,0};
        require(!getLineIntersections(a,b,c,d,first,second,segment,0,0));
        // ELF 002B1763: unordered lower bound chooses A's bound in the equal-maximum arm.
        a={0,0}; b={10,10}; c={nan,2}; d={10,10};
        require(getBoxIntersections(a,b,c,d,first,second));
        require(first.x==0 && first.y==2 && second.x==10 && second.y==10);
        // ELF 002B14EB: unordered maximum takes the below-or-unordered arm.
        c={2,2}; d={nan,10}; require(getBoxIntersections(a,b,c,d,first,second));
        require(first.x==2 && std::isnan(second.x) && first.y==0 && second.y==0);
        require(!isInBox({nan,0},a,b) && isInBox({0,0},a,b));
    }
    std::printf("AI decision fixture block %u: %u checks passed\n",block,checks); std::fflush(stdout);
}
int main()
{
#if defined(__x86_64__)
    const unsigned blocks=26;
#else
    const unsigned blocks=9;
#endif
    for(unsigned block=0;block<blocks;++block) {
        const pid_t child=fork(); if(child<0) return 1;
        if(child==0) { run(block); std::_Exit(0); }
        int status=0; if(waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status)) return 1;
    }
#if defined(__x86_64__)
    std::puts("AI decision fixtures: all independent blocks passed");
#else
    std::puts("AI decision fixtures: existing blocks passed; x87 event cases require x86-64");
    return 77;
#endif
}
