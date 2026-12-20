// [TEMP] [CHOSEN, not recovered] Navigation callbacks within the existing isolated bot setup.
#pragma once
#include "../../BF2/AI/AIDLL/AI/Main/AIPathfinding.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalReal.h"
namespace retail_seam { namespace access {
RETAIL_MEMBER(NavPoints,BotNavigation,std::vector<BotNavigation::NavigationPoint>,m_navigationPoints)
RETAIL_MEMBER(NavPointIndex,BotNavigation,unsigned int,m_currentPoint)
RETAIL_MEMBER(NavObstacles,BotNavigation,std::vector<unsigned int>,m_obstacles)
RETAIL_MEMBER(NavAngleTime,BotNavigation,double,m_lastAngleDiffTest)
RETAIL_MEMBER(NavAngle,BotNavigation,float,m_largestAngleDiff)
RETAIL_MEMBER(NavTraceMap,BotNavigation,int,m_traceMapIndex)
RETAIL_MEMBER(NavMap,BotNavigation,int,m_mapIndex)
RETAIL_MEMBER(NavTracePosition,BotNavigation,Vec3,m_tracePosition)
RETAIL_MEMBER(NavInfantryPolygon,BotNavigation,int,m_infantryPolygon)
RETAIL_MEMBER(NavInfantryIsland,BotNavigation,int,m_infantryIsland)
RETAIL_MEMBER(InfoMobile,Information,IPIMobile*,m_mobile)
RETAIL_MEMBER(InfoPhysical,Information,IPIPhysical*,m_physical)
RETAIL_MEMBER(PoseRequest,BotMain,int,m_requestedSoldierPose)
RETAIL_MEMBER(PoseActive,BotMain,bool,m_poseInputActive)
RETAIL_MEMBER(PoseForced,BotMain,bool,m_forcePose)
}}
namespace navigation_fixture {
struct Pathfinding : AIPathfinding {
    int getTraceMapIndex() const override { return -1; }
};
struct Physical : IPIPhysicalReal {
    Physical():IPIPhysicalReal(nullptr) {}
    float radius=0;
    float getSmallestRadius() const override { return radius; }
};
struct InformationView : plane_fixture::InformationView {
    InformationView():plane_fixture::InformationView(nullptr) {}
    IPIPhysical* replacement=nullptr;unsigned positionReads=0;
    Vec3& getPosition() override {
        ++positionReads;
        if (replacement) this->*member(retail_seam::access::InfoPhysical{})=replacement;
        return position;
    }
};
struct PoseObject : plane_fixture::Object {
    SoldierPose getSoldierPose() const override { return SPCrouching; }
};
static void run(unsigned block,BotProbe* bot,Timer& timer,InformationManager& manager,io::PlayerInput& input)
{
    BotNavigation* navigation=bot->getBotNavigation();
    if (block==48) {
        auto* owner=new PoseObject;
        auto* info=new InformationReal(owner,1u<<ITSoldier,0,0,0);
        bot->equipment(manager.getPool()->acquire(info));
        bot->*member(retail_seam::access::PoseRequest{})=SPCrouching;
        bot->*member(retail_seam::access::PoseActive{})=true;
        bot->*member(retail_seam::access::PoseForced{})=true;
        // Input setters only write mapped slots; no control map runs in this block.
        input.mappingFlags=(1ULL<<io::PICrouch)|(1ULL<<io::PILie);
        timer.time=.13;input.setInput(io::PICrouch,.37f);input.setInput(io::PILie,.91f);
        bot->pollRequestedSoldierPose();
        equal("0018D5FE crouch",input.inputs[io::PICrouch],1.f);
        equal("0018D0A4 lie released",input.inputs[io::PILie],0.f);
        equal("0018D0AF pose inactive",bot->*member(retail_seam::access::PoseActive{}),false);
        equal("0018CF9F force cleared",bot->*member(retail_seam::access::PoseForced{}),false);
        return;
    }
    auto* info=new InformationView;
    bot->equipment(manager.getPool()->acquire(info));
    if (block==49) {
        auto* mobile=new plane_fixture::Mobile;
        info->*member(retail_seam::access::InfoMobile{})=mobile;
        navigation->*member(retail_seam::access::NavPointIndex{})=0;
        auto& points=navigation->*member(retail_seam::access::NavPoints{});
        points.resize(1);points[0].m_position={0,0,1};
        navigation->*member(retail_seam::access::NavAngleTime{})=0;
        navigation->*member(retail_seam::access::NavAngle{})=.37f;
        timer.time=.1;float output=-1;
        equal("0019418F cached result",navigation->getLargestAngleDiff(output),true);
        equal("00194181 cached angle",output,.37f);
        equal("00194171 cached path skips position",info->positionReads,0u);
        timer.time=std::numeric_limits<double>::quiet_NaN();
        equal("00194171 unordered recomputes",navigation->getLargestAngleDiff(output),true);
        // 00194553 calls getSignedDiffAngleToDir: ACOSF at 0036C4F3 takes
        // binary32 zero, then 0036C4F8/0036C504 subtract its live answer from
        // binary32 0x1.921fb6p+0 (1.57079637050628662109375), not exact pi/2.
        // With the documented extended library value policy, acosf(0) returns
        // binary80 pi/2: 0x1.921fb54442d1846ap+0. Their live difference is
        // approximately 4.37113900018e-8; FSTP at 00194566 yields
        // 0x1.777a5cp-25. ANDNPS preserves this positive difference. This uses
        // the library-value policy, not a claim about the unidentified retail libm.
        equal("00194664 fresh angle",output,0x1.777a5cp-25f);
        equal("0019419C timestamp stores NaN",std::isnan(navigation->*member(retail_seam::access::NavAngleTime{})),true);
    } else if (block==50) {
        auto* physical=new Physical;auto* replacement=new Physical;
        volatile float radius=1.00000011920928955078125f;
        physical->radius=radius;info->position={radius,0,0};
        info->*member(retail_seam::access::InfoPhysical{})=physical;
        auto& obstacles=navigation->*member(retail_seam::access::NavObstacles{});
        obstacles={0,bot->getCurrentEquipment()};
        equal("00194DF6..00194E0C rounded distance versus live radius square",
              navigation->pointWithinObstacleRadius({0,0,0}),true);
        info->replacement=replacement;
        equal("00194D84 physical retained across position callback",
              navigation->pointWithinObstacleRadius({0,0,0}),true);
        equal("00194D94 position callback count",info->positionReads,2u);
    } else {
        auto* pathfinding=new Pathfinding;IAIPathfinding::instance=pathfinding;
        auto* mobile=new plane_fixture::Mobile;
        info->*member(retail_seam::access::InfoMobile{})=mobile;
        volatile float epsilon=1.1920928955078125e-7f,tail=-1e-20f;
        const IPIMobile::ValidPos valid={31,37,{epsilon,0,0}};
        mobile->setLastValidPositions(valid,valid,valid);
        navigation->*member(retail_seam::access::NavTraceMap{})=-1;
        navigation->*member(retail_seam::access::NavMap{})=7;
        navigation->*member(retail_seam::access::NavTracePosition{})={tail,0,0};
        navigation->*member(retail_seam::access::NavInfantryPolygon{})=13;
        navigation->*member(retail_seam::access::NavInfantryIsland{})=17;
        unsigned polygon=0,island=0;Vec3 position={0,0,0};
        navigation->getTraceData(-1,polygon,island,position);
        equal("0019509E live X refreshes polygon",polygon,31u);
        equal("00195049 refreshed island",island,37u);
        equal("00194FD2 refreshed X",position.x,static_cast<float>(epsilon));
        equal("00195040 infantry cache refreshed",navigation->*member(retail_seam::access::NavInfantryPolygon{}),31);
    }
}
}
