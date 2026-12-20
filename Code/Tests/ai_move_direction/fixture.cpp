// [TEMP] [CHOSEN, not recovered] Uses the navigation fixture's registry setup.
// Each scenario has a child process. Heap probes and image globals are not torn down;
// stack collaborators unwind before _Exit.
#include "replay.h"
#include "../ai_numeric_equal.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMain.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotMemory.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/BotNavigation.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/InformationReal.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalKnown.h"
#include "../../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../BF2/AI/AIDLL/AI/Main/InformationManager.h"
#include "../../BF2/AI/AIDLL/AI/Main/AISettings.h"
#include "../../BF2/AI/AIDLL/AI/Main/AIRandom.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/AI/AIInterface/Module/BFConsole.h"
#include "../../BF2/IO/Input/PlayerInput.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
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
template<class A,class B> static void equal(const char* address,A actual,B expected)
{
    ++checks;
    if (ai_fixture::sameNumber(actual,expected)) return;
    std::fprintf(stderr,"AI move direction fixture assertion %u at ELF %s: actual %.21Lg, expected %.21Lg\n",
                 checks,address,static_cast<long double>(actual),static_cast<long double>(expected));
    std::fflush(stderr); std::abort();
}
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
    unsigned equipment=0;
    BotNavigation* navigation=nullptr;
    InformationManager* replacementManager=nullptr;
    explicit BotProbe(io::PlayerInput& input)
        : BotMain(nullptr,1,nullptr,0,0,nullptr,new BotMemory(),nullptr,1,nullptr,nullptr)
    { m_playerInput=&input; }
    unsigned getCurrentEquipment() const override
    {
        if (replacementManager) informationManager=replacementManager;
        return equipment;
    }
    unsigned getChangeTarget() const override { return ~0u; }
    unsigned getRepairTarget() const override { return ~0u; }
    BotNavigation* getBotNavigation() override { return navigation; }
};
struct Position : InformationReal {
    Vec3 position={0,0,0};
    Position() : InformationReal(nullptr,0,0,0,0) {}
    Vec3& getPosition() override { return position; }
};
struct Move : BAPAMoveTo {
    explicit Move(Bot* bot) : BAPAMoveTo(bot) { m_endCondition=nullptr; }
    bool execute(Bot*,bool&,bool&) override { std::abort(); }
    int usesPathfinding() override { return 0; }
    int withinDistance() override { std::abort(); }
};
struct Physical : IPIPhysicalKnown {
    mutable unsigned reads=0;
    explicit Physical(Information* information) : IPIPhysicalKnown(information) {}
    float getSmallestRadius() const override { ++reads; return 2; }
};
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
    if (block==4) {
        input.mappingFlags=~0ULL;
        for (float& value:input.inputs) value=.25f;
        bool done=false;
        // ELF 002AAA10..002AAC61: look and trigger releases precede no movement lookup.
        equal("002AAA39",retail_seam::ai_move_direction::resetBoat(bot,false,true,true,done),1);
        equal("002AAA10",done,true);
        for (unsigned i=0;i<64;++i) {
            const bool released=i==4 || i==5 || i==8 || i==10 || (i>=14 && i<=32) || i==37 || i==38;
            equal("002AAA59..002AAC5C",input.inputs[i],released ? 0.0f : .25f);
        }
        std::printf("AI move direction fixture block %u: %u checks passed\n",block,checks); std::fflush(stdout);
        return;
    }
    Position equipment; bot->equipment=manager.getPool()->acquire(&equipment);
    if (block==5) {
        bot->navigation=new BotNavigation(bot);
        auto& obstacles=const_cast<std::vector<unsigned>&>(bot->navigation->getObstacles());
        Position ahead,behind;
        ahead.position={5,0,0}; behind.position={-7,0,0};
        Physical* frontPhysical=new Physical(&ahead); Physical* backPhysical=new Physical(&behind);
        equal("002AF1F6",ahead.setPhysical(frontPhysical),true);
        equal("002AF1F6",behind.setPhysical(backPhysical),true);
        obstacles.push_back(bot->equipment);
        obstacles.push_back(~0u);
        obstacles.push_back(manager.getPool()->acquire(&ahead));
        obstacles.push_back(manager.getPool()->acquire(&behind));
        float front=10,back=20; const Vec3 origin={0,0,0},direction={1,0,0};
        retail_seam::ai_move_direction::obstacleSpace(bot,origin,direction,front,back,~0u);
        equal("002AF3A1",front,3.0f); equal("002AF4BB",back,5.0f);
        equal("002AF21D",frontPhysical->reads,1u); equal("002AF21D",backPhysical->reads,1u);
        std::printf("AI move direction fixture block %u: %u checks passed\n",block,checks); std::fflush(stdout);
        return;
    }
    Move* move=new Move(bot);
    InformationManager* replacement=nullptr;
    if (block==6) {
        replacement=new InformationManager();
        bot->replacementManager=replacement;
    }
    Vec2 result={-8,-9},target={3,4};
    if (block==0) {
        // ELF 001D58F9..001D5924: cached result returns before equipment/pathfinding.
        move->m_nextDirTime=1; move->m_cachedDir={.25f,-.5f}; move->m_cachedResult=true;
        timer.reads=0;
        equal("001D5924",retail_seam::ai_move_direction::direction(*move,nullptr,target,result,nullptr,false),true);
        equal("001D5919",result.x,.25f); equal("001D591F",result.y,-.5f);
    } else {
        Position obstacle;
        if (block==2) target={0,0};
        if (block==3) {
            // ELF 001D608E: the positive dot takes straight scaling, not the outward detour.
            obstacle.position={1,0,0}; move->m_obstacle=manager.getPool()->acquire(&obstacle);
            move->m_obstaclePosition={1,0}; move->m_obstacleRadius=10;
            move->m_avoidPoint={4,0}; move->m_avoidDistance=3;
            move->m_coordinate={100,0,100}; move->m_avoiding=false; target={4,0};
        }
        timer.reads=0;
        equal("001D6222",retail_seam::ai_move_direction::direction(*move,bot,target,result,nullptr,false),false);
        equal("001D6311",result.x,(block==1 || block==6) ? .6f : 1.0f);
        equal("001D6313",result.y,(block==1 || block==6) ? .8f : 0.0f);
        equal("001D6222",move->m_cachedResult,false);
        equal("001D6214",move->m_cachedDir.x,result.x); equal("001D621C",move->m_cachedDir.y,result.y);
        if (block==6) equal("001D595A..001D5967",informationManager==replacement,true);
    }
    equal("001D58F0",timer.reads,1u);
    std::printf("AI move direction fixture block %u: %u checks passed\n",block,checks); std::fflush(stdout);
}
int main()
{
    unsigned failed=0;
    for (unsigned block=0;block<7;++block) {
        const pid_t child=fork();
        if (child<0) { std::perror("AI move direction fixture fork"); ++failed; continue; }
        if (!child) { run(block); std::_Exit(0); }
        int status=0; pid_t waited;
        do { waited=waitpid(child,&status,0); } while (waited<0 && errno==EINTR);
        if (waited!=child || !WIFEXITED(status) || WEXITSTATUS(status)) {
            std::fprintf(stderr,"AI move direction fixture block %u failed (status %d)\n",block,status); ++failed;
        }
    }
    if (failed) return 1;
    std::puts("AI move direction fixture: 7 blocks passed");
}
