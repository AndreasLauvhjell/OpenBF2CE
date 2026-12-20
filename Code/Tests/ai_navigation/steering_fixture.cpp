// [TEMP] [CHOSEN, not recovered] Real AI classes with the navigation fixture's registry setup.
#include "steering_replay.h"
#include "../ai_numeric_equal.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMain.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMemory.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/InformationReal.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPALookInDir.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPConTrue.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPConFalse.h"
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
#include <cstdio>
#include <cstdlib>
#include <new>
#include <type_traits>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::ai;
namespace r=retail_seam::ai_steering;
namespace retail_seam { namespace access {
RETAIL_MEMBER(Equipment,BotMain,unsigned int,m_currentEquipment)
}}
namespace dice { namespace hfe { namespace ai {
IBFTimer::IBFTimer() {} IBFTimer::~IBFTimer() {}
IBFModuleCourier::IBFModuleCourier() {} IBFModuleCourier::~IBFModuleCourier() {}
}}}
static unsigned checks;
template<class A,class B> static void equal(const char* address,A actual,B expected)
{
    ++checks;
    if (ai_fixture::sameNumber(actual,expected)) return;
    std::fprintf(stderr,"AI steering fixture assertion %u at ELF %s: actual %.21Lg, expected %.21Lg\n",
                 checks,address,static_cast<long double>(actual),static_cast<long double>(expected));
    std::fflush(stderr); std::abort();
}
struct Timer : IBFTimer {
    double getGameTime() const override { return 0; }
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
template<class Entry> static void refuses(const char* address,Entry& entry,BotProbe* bot)
{
    bool ok=true,done=false;
    equal(address,r::execute(entry,nullptr,bot,ok,done),true);
    equal(address,ok,false); equal(address,done,true);
}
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
    io::PlayerInput input; BotProbe* bot=new BotProbe(input);
    if (block==0) {
        BotNavigation* nav=new BotNavigation(bot);
        r::closest(*nav); equal("001949D0",nav->getTargetDistance(),0);
        r::optimize(*nav); // ELF 00193805: empty points return before a position dispatch.
        r::space(*nav); equal("00192915",nav->getSpaceLeft(),0); equal("00192915",nav->getSpaceRight(),0);
    } else if (block==1) {
        EntryBoatMoveTo entry; refuses("002B2290",entry,bot);
    } else if (block==2) {
        EntryBoatMoveToObject entry; refuses("002B33F0",entry,bot);
    } else if (block==3) {
        EntryCarMoveTo entry; refuses("002B4381",entry,bot);
    } else if (block==4) {
        // ELF 002C401E reads equipment parts before checking them; keep a real information record.
        InformationReal equipment(nullptr,0,0,0,0);
        const unsigned handle=manager.getPool()->acquire(&equipment); bot->equipment(handle);
        EntryTankMoveTo entry; refuses("002C4658",entry,bot);
    } else if (block==5) {
        InformationReal equipment(nullptr,0,0,0,0);
        const unsigned handle=manager.getPool()->acquire(&equipment); bot->equipment(handle);
        EntryTankMoveToObject entry; refuses("002C5920",entry,bot);
    } else if (block==6) {
        InformationReal equipment(nullptr,0,0,0,0); const Vec3 zero={0,0,0};
        equal("002CE3F0",retail_seam::ai_navigation::aimPlane(bot,&equipment,zero,0,0,0,zero,zero,zero,&input),false);
    } else if (block<9) {
        const Vec3 direction={0,0,1};
        BAPALookInDir look(direction,1,block==7 ? static_cast<BAPCondition*>(new BAPConTrue())
                                               : static_cast<BAPCondition*>(new BAPConFalse()),0,0);
        EntryMouseTurretLookAt entry; bool ok=false,done=false;
        equal("002B9F74",r::execute(entry,&look,bot,ok,done),true);
        equal("002B9F56/002BA220",done,true);
        equal("002B9F65/002BA22F",ok,block==7);
        equal("002B9F71",look.m_deviation,3.14159274f);
    } else {
        const Vec3 direction={0,0,1};
        BAPAAimAtPoint aim(nullptr,nullptr,direction,
            block==9 ? static_cast<BAPCondition*>(new BAPConTrue())
                     : static_cast<BAPCondition*>(new BAPConFalse()),0,0,nullptr,nullptr);
        EntryMouseTurretAimAt entry; bool ok=false,done=false;
        equal("002B979C",r::execute(entry,&aim,bot,ok,done),true);
        equal("002B9787/002B9CFC",done,true);
        equal("002B978A/002B9CFF",ok,block==9);
        equal("002B9796",aim.m_lastYawError,3.14159274f);
    }
    std::printf("AI steering fixture block %u: %u checks passed\n",block,checks); std::fflush(stdout);
}
int main()
{
    unsigned failed=0;
    for (unsigned block=0;block<11;++block) {
        const pid_t child=fork();
        if (child<0) { std::perror("AI steering fixture fork"); ++failed; continue; }
        if (!child) { run(block); std::_Exit(0); }
        int status=0; pid_t waited;
        do { waited=waitpid(child,&status,0); } while (waited<0 && errno==EINTR);
        if (waited!=child || !WIFEXITED(status) || WEXITSTATUS(status)) {
            std::fprintf(stderr,"AI steering fixture block %u failed (status 0x%x)\n",block,status); ++failed;
        }
    }
    if (failed) return 1;
    std::puts("AI steering fixtures: all independent blocks passed");
}
