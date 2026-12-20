// [TEMP] [CHOSEN, not recovered] Production strategic-area geometry with initialized boundaries.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIStrategicEntity/AIStrategicArea.h"
namespace strategic_geometry_fixture {
struct Game : FormationGame {
    Vec3 centre={0,0,0};float radius=1;
    bool getControlPointInfo(unsigned,Vec3& p,float& r,bool& active) const override {
        p=centre;r=radius;active=true;return true;
    }
};
struct Area : AIStrategicArea {
    Area():AIStrategicArea("fixture",0u,1.f) {}
    Vec3 order={0,0,0};
    bool hasObjectTypeFlag(StrategicObjectType) const override {return true;}
    Vec3 getOrderPos(int,int) const override {return order;}
};
static void bridge(InformationManager& registry)
{
    using namespace squad_fixture_checks;
    auto* objects=new AIStrategicObjectManager;Players players;Player player;player.side=2;
    players.entries[7]=&player;CommonSingletonServer::m_iaiPlayerFactory=&players;
    Object owners[2];InformationView* info[2];
    AIStrategicObjectManager::BridgeSegment* records[2];
    auto& bridges=objects->*member(retail_seam::access::BridgeSegments{});
    for(int i=0;i<2;++i){
        info[i]=new InformationView(&owners[i]);owners[i].handle=registry.getPool()->acquire(info[i]);
        records[i]=new AIStrategicObjectManager::BridgeSegment;
        records[i]->isDestroyed=true;records[i]->m_i4=7;records[i]->m_object=&owners[i];
        records[i]->m_position={static_cast<float>(i+1),.37f,.91f};bridges.push_back(records[i]);
    }
    unsigned differences=0;
    for(unsigned i=0;i<128;++i){
        const Vec3 p={.13f+i*.00137f,.37f,.91f};info[0]->position=p;info[1]->position=p;
        const long double live=squareInstructions(p,{0,0,0});volatile float stored=live;
        const unsigned selected=static_cast<long double>(stored)>live?1:0;
        Vec3 position={};float distance=-1;
        equal("0034A0B4 production closest bridge",objects->getClosestDestroyedBridgeSegment({0,0,0},true,1,position,distance)==&owners[selected],true);
        equal("0034A0D3 selected bridge square store",distance,stored);
        equal("0034A0DE selected record position",position.x,static_cast<float>(selected+1));
        differences+=selected;
    }
    equal("0034A0B4 corpus distinguishes float comparison",differences>0,true);
}
static void run(unsigned block)
{
    squad_fixture_checks::Pathfinding path;IAIPathfinding::instance=&path;
    Game game;CommonSingletonServer::m_iaiGame=&game;
    auto* area=new Area;
    if(block==98){
        const Vec3 a={.13f,.37f,.91f},b={std::nextafter(.13f,0.f),.37f,.91f};
        area->addFlankPosition(a,{1,2,3});area->addFlankPosition(b,{4,5,6});
        Vec3 first={},second={};
        equal("003390C6 production flanking candidate found",area->getClosestFlankingPositions({0,0,0},first,second),true);
        equal("003390C6 live best chooses closer equal-float-distance point",first.x,b.x);
        equal("003390E1 paired flank output",second.x,4.f);
        const long double sa=squad_fixture_checks::squareInstructions(a,{0,0,0});
        const long double sb=squad_fixture_checks::squareInstructions(b,{0,0,0});
        equal("003390C6 reference distances order",sb<sa,true);
        equal("003390C6 old float distances coincide",static_cast<float>(sa),static_cast<float>(sb));
        return;
    }
    unsigned differences=0;
    for(unsigned i=0;i<128;++i){
        area->order={.13f+i*.00137f,.37f,.91f};
        const long double square=squad_fixture_checks::squareInstructions(area->order,game.centre);
        long double root;__asm__ volatile("fldt %1; fsqrt; fstpt %0":"=m"(root):"m"(square):"st");
        game.radius=static_cast<float>(root);
        const bool expected=root>static_cast<long double>(game.radius);
        equal("003399A7 production live root/radius comparison",area->isOrderPosOutsideCpRadius(0,1),expected);
        volatile float dx=area->order.x,dy=area->order.y,dz=area->order.z;
        volatile float oldSquare=dx*dx+dy*dy+dz*dz;
        differences+=expected!=(std::sqrt(oldSquare)>game.radius);
    }
    equal("003399A7 corpus distinguishes float root",differences>0,true);
    area->order.x=std::numeric_limits<float>::quiet_NaN();
    equal("003399AB unordered root is not outside",area->isOrderPosOutsideCpRadius(0,1),false);
}
}
