// [TEMP] [CHOSEN, not recovered] Observe production mine probes at the pathfinding boundary.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/AIMineManager.h"
namespace retail_seam { namespace access {
struct MineSeed {
    using Type=unsigned (AIMineManager::*)(AIMineManager::MineInfo&);
    friend Type member(MineSeed);
};
template struct Expose<MineSeed,&AIMineManager::findSeedPolygonForAPMine>;
}}
namespace mine_fixture {
struct Path : navigation_fixture::Pathfinding {
    mutable std::vector<Vec3> probes;
    bool getPolygon(const Vec3& p,int,unsigned& polygon,unsigned& tree,int) const override {
        probes.push_back(p);polygon=~0u;tree=~0u;return false;
    }
};
static __attribute__((noinline)) float coordinate(float axis,float distance,float origin)
{
    float result;
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
        :"=m"(result):"m"(axis),"m"(distance),"m"(origin):"st");
    return result;
}
static void run()
{
    Path path;IAIPathfinding::instance=&path;
    // The seed search never reads the manager's members.
    alignas(AIMineManager) unsigned char storage[sizeof(AIMineManager)]={};
    auto* manager=reinterpret_cast<AIMineManager*>(storage);
    CommonSingletonServer::m_iAIMineManager=manager;
    new(manager) AIMineManager;
    AIMineManager::MineInfo info;unsigned differences=0;
    for(unsigned i=0;i<128;++i){
        info.m_transform.m[8]=.13f+i*.00137f;info.m_transform.m[9]=.37f;info.m_transform.m[10]=.91f;
        info.m_transform.m[12]=.91f;info.m_transform.m[13]=.13f;info.m_transform.m[14]=.37f;
        path.probes.clear();
        equal("002E05AA missing mine seed",(manager->*member(retail_seam::access::MineSeed{}))(info),~0u);
        equal("002E05A1 seven mine probes",path.probes.size(),7u);
        for(unsigned step=0;step<7;++step)for(unsigned axis=0;axis<3;++axis){
            const float expected=coordinate(info.m_transform.m[8+axis],static_cast<float>(step),info.m_transform.m[12+axis]);
            equal("002E0555..55D production translated probe",(&path.probes[step].x)[axis],expected);
            volatile float product=info.m_transform.m[8+axis]*static_cast<float>(step);
            differences+=expected!=product+info.m_transform.m[12+axis];
        }
    }
    equal("002E0555 corpus distinguishes product store",differences>0,true);
}
}
