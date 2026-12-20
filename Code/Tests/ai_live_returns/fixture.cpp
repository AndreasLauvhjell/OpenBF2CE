// [TEMP] [CHOSEN, not recovered] Real AI objects with the decision fixture's registry setup.
// Each scenario owns a child process; game startup and image-global teardown are excluded.
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMemory.h"
#include "../ai_numeric_equal.h"
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviour/BotBehaviour.h"
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviour/UrgeCurve.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIMobileReal.h"
#include "../../BF2/AI/AIDLL/AI/AIPathFinding/AerialHeightMap/AerialHeightMap.h"
#include "../../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../BF2/AI/AIDLL/AI/Main/InformationManager.h"
#include "../../BF2/AI/AIDLL/AI/Main/AISettings.h"
#include "../../BF2/AI/AIDLL/AI/Main/AIRandom.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/AI/AIInterface/Module/BFConsole.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <new>
#include <type_traits>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::ai;
namespace dice { namespace hfe { namespace ai {
IBFTimer::IBFTimer() {} IBFTimer::~IBFTimer() {}
IBFModuleCourier::IBFModuleCourier() {} IBFModuleCourier::~IBFModuleCourier() {}
}}}
static unsigned checks;
static void require(bool value) {++checks;if(!value){std::fprintf(stderr,"AI return fixture assertion %u\n",checks);std::abort();}}
struct Timer : IBFTimer {
    double now=7; mutable unsigned reads=0;
    double getGameTime() const override {++reads;return now;}
    double getTimeIncrease() const override {return 1.0/60;}
    UpdateTimeScalar getUpdateTime() const override {std::abort();}
    double getWallClockTime() const override {return 1;}
    void setPause(bool) override {std::abort();}
    bool getPause() override {std::abort();}
    void reset() override {std::abort();}
};
struct Courier : IBFModuleCourier {
    void initSingletons() override {std::abort();}
    void clearSingletons() override {std::abort();}
    void aiMainInit() override {std::abort();}
    void reset() override {std::abort();}
    bool getAIMessageSettings(int,AIRadioMessageSettings&) override {std::abort();}
    bool getVoiceFromAiMessageType(AIRadioMessageType,int&) override {return false;}
};
struct Behaviour : BotBehaviour {
    explicit Behaviour(UrgeCurve* curve):BotBehaviour(nullptr,curve) {m_index=3;m_queue=0;}
    float calculateUrgency(Bot*,bool,float) override {std::abort();}
};
struct Mobile : IPIMobileReal {
    Mobile():IPIMobileReal(nullptr) {}
    Vec3 speed={1,1,1}; unsigned calls=0; double time=0;
    const Vec3& getSpeed() override {return speed;}
    void setTime(double value) override {++calls;time=value;}
};
static void run(unsigned block)
{
    Timer timer;Courier courier;
    CommonSingletonServer::m_iBFTimer=&timer;
    CommonSingletonServer::m_iBFModuleCourier=&courier;
    std::aligned_storage<sizeof(AISettings),alignof(AISettings)>::type settingsStorage;
    AISettings* settings=reinterpret_cast<AISettings*>(&settingsStorage);
    CommonSingletonServer::m_iaiSettings=static_cast<IAISettings*>(settings);
    CommonSingletonServer::m_iaiSettingsModifier=static_cast<IAISettingsModifier*>(settings);
    new(settings) AISettings();
    InformationManager manager;informationManager=&manager;
    AIRandom random;random.init();
    if(block==0) {
        // ELF 0018F2F5..0018F30D forwards the virtual answer without a float store.
        UCLinear curve(.3f,.7f);Behaviour behaviour(&curve);BotMemory memory;
        memory.m_int0=3;memory.m_double16=1;
        const float slope=.3f,x=2,offset=.7f;long double expected=0;
#if defined(__x86_64__)
        __asm__ volatile("flds %1; fmuls %2; fadds %3; fstpt %0"
            :"=m"(expected):"m"(slope),"m"(x),"m"(offset):"st");
        require(ai_fixture::sameNumber(memory.modifyBehaviourUrgency(&behaviour,3),expected));
        require(expected!=static_cast<float>(expected));
#endif
        memory.m_int0=-1;require(memory.modifyBehaviourUrgency(&behaviour,3)==1);
    } else if(block==1) {
        AerialHeightMap map;
        require(map.getGroundHeight({0,0,0})==9999);
        map.m_cellSize=1;map.m_origin={0,0};map.m_width=2;map.m_height=2;
        map.m_heights=new unsigned short[4]{65535,17,31,63};
        const Vec3 position={.5f,.1f,.5f};const float ground=65535;long double expected=0;
#if defined(__x86_64__)
        // ELF 00313984..00313995: position.y minus the exact grid-height return.
        __asm__ volatile("flds %1; fsubs %2; fstpt %0"
            :"=m"(expected):"m"(position.y),"m"(ground):"st");
        require(ai_fixture::sameNumber(map.getAltitude(position),expected));
        require(expected!=static_cast<float>(expected));
#endif
        require(map.getGroundHeight(1.5f,.5f)==17 && map.getGroundHeight(.5f,1.5f)==31);
    } else {
        Mobile mobile;IPIMobile* const base=&mobile;long double expected=0;
#if defined(__x86_64__)
        // ELF 002EFAAF..002EFAD7: live FSQRT answer, compared through the real virtual slot.
        const float one=1;
        __asm__ volatile("flds %1; fmul %%st(0); flds %1; fmul %%st(0); faddp; "
            "flds %1; fmul %%st(0); faddp; fsqrt; fstpt %0"
            :"=m"(expected):"m"(one):"st","st(1)");
        require(ai_fixture::sameNumber(base->getSpeedMagnitude(),expected) && expected!=static_cast<float>(expected));
#endif
        // ELF 002EF897..002EF8A3: exactly one timer read and the double argument dispatch.
        mobile.IPIMobileReal::setTime();require(mobile.calls==1 && mobile.time==7 && timer.reads==1);
        mobile.IPIMobile::setTime();require(mobile.calls==2 && timer.reads==2);
    }
    std::printf("AI live return fixture block %u: %u checks passed\n",block,checks);std::fflush(stdout);
}
int main()
{
#if !defined(__x86_64__)
    std::fputs("AI live return fixture requires x86_64 instruction oracles\n",stderr);
    return 77;
#else
    for(unsigned block=0;block<3;++block) {
        const pid_t child=fork();if(child<0)return 1;
        if(child==0){run(block);std::_Exit(0);}
        int status=0;if(waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status))return 1;
    }
    std::puts("AI live return fixtures: all independent blocks passed");
#endif
}
