// [TEMP] [CHOSEN, not recovered] Real AI objects with the decision fixture's registry setup.
// Every block owns a child process. _Exit excludes image-global and object teardown.
#include "replay.h"
#include "../ai_numeric_equal.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMain.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMemory.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/SensingAgent.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPAAimAtPoint.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPConTrue.h"
#include "../../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../BF2/AI/AIDLL/AI/Main/InformationManager.h"
#include "../../BF2/AI/AIDLL/AI/Main/AISettings.h"
#include "../../BF2/AI/AIDLL/AI/Main/AIRandom.h"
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
#include <cerrno>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::ai;
namespace r = retail_seam::ai_navigation;
namespace dice { namespace hfe { namespace ai {
IBFTimer::IBFTimer() {} IBFTimer::~IBFTimer() {}
IBFModuleCourier::IBFModuleCourier() {} IBFModuleCourier::~IBFModuleCourier() {}
}}}
static unsigned checks;
template<class A, class B>
static void equal(const char* address, const char* expression, A actual, B expected)
{
    ++checks;
    if (ai_fixture::sameNumber(actual,expected)) return;
    std::fprintf(stderr,"AI navigation fixture assertion %u at ELF %s (%s): actual %.21Lg, expected %.21Lg\n",
                 checks,address,expression,static_cast<long double>(actual),static_cast<long double>(expected));
    std::fflush(stderr);
    std::abort();
}
#define CHECK(address, actual, expected) equal(address, #actual, (actual), (expected))
struct Timer : IBFTimer {
    double now=0; mutable unsigned reads=0;
    double getGameTime() const override { ++reads; return now; }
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
    SensingAgent* sensing; unsigned reads=0;
    explicit BotProbe(io::PlayerInput& input)
        : BotMain(nullptr,1,nullptr,0,0,nullptr,new BotMemory(),nullptr,1,nullptr,nullptr)
    { m_playerInput=&input; sensing=new SensingAgent(nullptr,0); }
    SensingAgent* getSensingAgent() override { ++reads; return sensing; }
};
struct Move : BAPAMoveTo {
    explicit Move(Bot* bot) : BAPAMoveTo(bot) {}
    bool execute(Bot*,bool&,bool&) override { std::abort(); }
    int usesPathfinding() override { std::abort(); }
    int withinDistance() override { std::abort(); }
};
namespace retail_seam { namespace access {
RETAIL_MEMBER(LastAction,BotNavigation,double,m_double168)
RETAIL_MEMBER(Stuck,BotNavigation,bool,m_flag192)
RETAIL_MEMBER(Active,BotNavigation,bool,m_flag193)
}} using namespace retail_seam::access;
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
    if (block==0) {
        // ELF 001CD9F0..001CDA13: the real constructor initializes all ten entries to zero.
        auto* aim=new BAPAAimAtPoint(nullptr,nullptr,{0,0,0},new BAPConTrue(),0,0,nullptr,nullptr);
        CHECK("001CDA13",r::average(*aim),0);
        aim->m_pitchErrors[0]=std::ldexp(1.0f,60); aim->m_pitchErrors[1]=1;
        aim->m_pitchErrors[2]=-std::ldexp(1.0f,60);
        CHECK("001CDA13",r::average(*aim),.1f);
        aim->m_pitchErrors[3]=std::numeric_limits<float>::quiet_NaN();
        CHECK("001CDA13",std::isnan(r::average(*aim)),true);
    } else if (block==1) {
        io::PlayerInput input; input.mappingFlags=~0ULL;
        for (float& value : input.inputs) value=.25f;
        BotProbe* bot=new BotProbe(input); BotNavigation* nav=new BotNavigation(bot);
        nav->*member(LastAction{})=0;
        // Both sensing constructors reset their timer. Count only the navigation call below.
        timer.reads=0;
        // ELF 00191C2E..00191CB1: empty paths still release a mapped action after one second.
        timer.now=1;
        CHECK("00191CA2",r::progress(*nav),true);
        CHECK("00191C4B",input.inputs[9],.25f);
        CHECK("00191C2E",timer.reads,1u);
        timer.now=2;
        CHECK("00191CA2",r::progress(*nav),true);
        CHECK("00191C84",input.inputs[9],0);
        CHECK("00191C2E",timer.reads,2u);
        input.inputs[9]=.25f; input.mappingFlags=0;
        CHECK("00191CA2",r::progress(*nav),true);
        CHECK("00191C7C",input.inputs[9],.25f);
        input.mappingFlags=~0ULL;
        // ELF 00191C37..00191C4B: 1 + 2^-54 exceeds one without a binary64 spill.
        nav->*member(LastAction{})=-std::ldexp(1.0,-54); timer.now=1;
        CHECK("00191CA2",r::progress(*nav),true);
        CHECK("00191C84",input.inputs[9],0);
        input.inputs[9]=.25f; timer.now=std::numeric_limits<double>::quiet_NaN();
        CHECK("00191CA2",r::progress(*nav),true);
        CHECK("00191C4B",input.inputs[9],.25f);
        // ELF 00192235..0019227E: refusal leaves both output flags and the point alone.
        nav->*member(Stuck{})=true; bool arrived=true,direct=false; Vec2 point={31,32};
        const unsigned before=timer.reads;
        CHECK("00192235",r::path(*nav,point,arrived,direct,0),false);
        CHECK("00192235",timer.reads,before);
        CHECK("00192235",arrived,true); CHECK("00192235",direct,false);
        CHECK("00192235",point.x,31); CHECK("00192235",point.y,32);
        nav->*member(Stuck{})=false; nav->*member(Active{})=false;
        CHECK("0019227E",r::path(*nav,point,arrived,direct,0),false);
        CHECK("0019227E",timer.reads,before+1);
        CHECK("0019227E",arrived,true); CHECK("0019227E",direct,false);
        CHECK("0019227E",point.x,31); CHECK("0019227E",point.y,32);
    } else {
        io::PlayerInput input; BotProbe* bot=new BotProbe(input); Move* move=new Move(bot);
        bot->sensing->setSprintFocusTarget(23); bot->sensing->setSprintFocus({4,5,6});
        // ELF 001D5694..001D56F5: one sensing dispatch, preserving the other focus arm's field.
        r::sprint(*move,bot,false,{1,2,3},17);
        CHECK("001D5694",move->getIsSprinting(),false);
        CHECK("001D5694",bot->reads,0u);
        CHECK("001D5694",bot->sensing->getSprintFocusTarget(),23u);
        r::sprint(*move,bot,true,{1,2,3},0xffffffffu);
        CHECK("001D56C9",move->getIsSprinting(),true);
        CHECK("001D56C9",bot->reads,1u);
        CHECK("001D56C9",bot->sensing->getSprintFocus().z,3);
        CHECK("001D56C9",bot->sensing->getSprintFocusTarget(),23u);
        r::sprint(*move,bot,true,{1,2,3},17);
        CHECK("001D56F5",bot->reads,2u);
        CHECK("001D56F5",bot->sensing->getSprintFocusTarget(),17u);
        CHECK("001D56F5",bot->sensing->getSprintFocus().x,0);
        CHECK("001D56F5",bot->sensing->getSprintFocus().y,0);
        CHECK("001D56F5",bot->sensing->getSprintFocus().z,0);
    }
    std::printf("AI navigation fixture block %u: %u checks passed\n",block,checks); std::fflush(stdout);
}
int main()
{
    unsigned failed=0;
    for (unsigned block=0; block<3; ++block) {
        const pid_t child=fork();
        if (child<0) { std::perror("AI navigation fixture fork"); ++failed; continue; }
        if (child==0) { run(block); std::_Exit(0); }
        int status=0; pid_t waited;
        do { waited=waitpid(child,&status,0); } while (waited<0 && errno==EINTR);
        if (waited!=child || !WIFEXITED(status) || WEXITSTATUS(status)) {
            std::fprintf(stderr,"AI navigation fixture block %u failed (wait %ld, status 0x%x)\n",
                         block,static_cast<long>(waited),status);
            ++failed;
        }
    }
    if (failed) { std::fprintf(stderr,"AI navigation fixtures: %u independent blocks failed\n",failed); return 1; }
    std::puts("AI navigation fixtures: all independent blocks passed");
}
