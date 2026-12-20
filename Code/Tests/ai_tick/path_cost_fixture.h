// [TEMP] [CHOSEN, not recovered] Real path costs in the isolated tick fixture.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIPathFinding/NavMesh/QTSearchNodeManager.h"
#include "../../BF2/AI/AIDLL/AI/AIPathFinding/Cluster/ClusterNodeManager.h"
#include "../../BF2/AI/AIDLL/AI/AIPathFinding/Cluster/ClusterGraph.h"
#include "../../BF2/AI/AIDLL/AI/AIPathFinding/Material/MaterialManager.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/CustomCurve.h"
#include <csignal>
namespace retail_seam { namespace access {
RETAIL_MEMBER(GraphClusters,ClusterGraph,Cluster*,m_clusters)
RETAIL_MEMBER(GraphPortals,ClusterGraph,ClusterPortal*,m_portals)
RETAIL_MEMBER(GraphClusterCount,ClusterGraph,unsigned int,m_numberOfClusters)
RETAIL_MEMBER(GraphPortalCount,ClusterGraph,unsigned int,m_numberOfPortals)
RETAIL_MEMBER(CostTreeNeighbours,QuadTree,unsigned int*,m_neighbours)
}}
namespace path_cost_fixture {
__attribute__((noinline)) static long double rootPlus(const Vec3& a,const Vec3& b,float cost)
{
    const long double square=squad_fixture_checks::squareInstructions(a,b);long double result;
    __asm__ volatile("fldt %1; fsqrt; fadds %2; fstpt %0"
        :"=m"(result):"m"(square),"m"(cost):"st");
    return result;
}
static void run(unsigned block)
{
    using namespace retail_seam::access;
    if(block==72) {
        CustomCurve curve([](float x){return x;},0,1,.25f);
        for(float input:{-.13f,1.13f,1.f}) {
            const pid_t child=fork();
            if(child<0) {std::perror("curve assertion fork");std::abort();}
            if(!child) {curve.calculateExtended(input,true);std::_Exit(0);}
            int status=0;pid_t waited;
            do {waited=waitpid(child,&status,0);}while(waited<0&&errno==EINTR);
            equal("0036D85D/0036D8D4 bounds assertion child",waited==child,true);
            equal("0036D85D/0036D8D4 bounds assertion stop",WIFSIGNALED(status)&&WTERMSIG(status)==SIGABRT,true);
        }
        return;
    }
    if(block==71) {
        EnemyStatistics statistics(1,.37f);statistics.m_samples=17;
        volatile float previous=.91f,previousCount=.13f,observation=.13f;volatile int observedCount=23;
        statistics.m_strength[0]=previous;statistics.m_count[0]=previousCount;
        float strength[1]={observation};int count[1]={observedCount};
        const auto expected=[](float old,float observation) {
            volatile float n=17,w=.37f;float first,result;
            __asm__ volatile("flds %2; fadds %3; flds %2; fdiv %%st(1); fmuls %4; fstps %0; "
                "flds %3; fdivp; fmuls %5; fadds %0; fstps %1"
                :"=&m"(first),"=m"(result):"m"(n),"m"(w),"m"(old),"m"(observation):"st","st(1)");
            return result;
        };
        const float expectedStrength=expected(previous,observation),expectedCount=expected(previousCount,static_cast<float>(observedCount));
        statistics.sample(strength,count);
        equal("003237C8 weighted strength",statistics.m_strength[0],expectedStrength);
        equal("003237FD weighted count",statistics.m_count[0],expectedCount);
        equal("00323812 sample count increments",statistics.m_samples,18);
        return;
    }
    if(block==70) {
        ClusterGraph graph;graph.clean();
        auto* clusters=new Cluster[1];auto* portals=new ClusterPortal[1];
        graph.*member(GraphClusters{})=clusters;graph.*member(GraphClusterCount{})=1;
        graph.*member(GraphPortals{})=portals;graph.*member(GraphPortalCount{})=1;
        clusters[0].m_firstPortal=0;clusters[0].m_numberOfPortals=1;clusters[0].m_walkable=1;
        portals[0].m_neighbourCluster=0;portals[0].m_polygon=7;portals[0].m_position={.13f,.37f,.91f};
        ClusterNodeManager manager;manager.setClusterGraph(&graph);manager.m_start={0,0,0};
        manager.m_goalPosition={.91f,.13f,.37f};ClusterNode start(0,0);
        start.m_portal=0xffff;start.m_g=.13f;
        equal("00321032 live cluster start cost",manager.calculateCost(&start,0),rootPlus(portals[0].m_position,manager.m_start,.13f));
        equal("003210FA live cluster heuristic",manager.calculateHeuristicCost(.37f,0,&start),rootPlus(manager.m_goalPosition,manager.m_start,.37f));
        // Live separation lies below .01; separately rounded binary32 sums tie.
        ClusterPortal other;other.m_neighbourCluster=0;other.m_polygon=7;other.m_position={0,0,0};
        // Use the XZ case below .01, independently derived from the listed squares.
        portals[0].m_position={0x1.999998p-4f,0,0x1.99999ap-16f};
        equal("00315038 live matching portal",graph.getCorrespongingPortalInNeighbour(&other,0),0u);
        return;
    }
    QuadTree tree(0);tree.clean();
    const unsigned polygonCount=(block==73||block==80)?2:1,indexCount=(block==73||block==80)?4:2;
    auto* polygons=new Polygon[polygonCount];auto* vertices=new Vec3[2]{{0,0,0},{.13f,.37f,.91f}};
    auto* indices=new unsigned int[indexCount];for(unsigned i=0;i<indexCount;++i)indices[i]=i%2;
    tree.*member(TreePolygons{})=polygons;tree.*member(TreeVertices{})=vertices;tree.*member(TreeIndices{})=indices;
    tree.*member(TreePolygonCount{})=polygonCount;tree.*member(TreeVertexCount{})=2;tree.*member(TreeIndexCount{})=indexCount;
    for(unsigned i=0;i<polygonCount;++i) {
        polygons[i].vertexCount=2;polygons[i].vertexOffset=2*i;polygons[i].m_material=1;
        polygons[i].cluster=0;polygons[i].m_normal={0,1,0};
    }
    MaterialManager materials;materials.setMaterialCost(1,.37f);
    QTSearchNodeManager manager(&tree);manager.m_materials=&materials;
    QTSearchNode goal(0,0);goal.m_position={.91f,.13f,.37f};manager.setGoal(manager.getNewNode(&goal));
    if(block==80) {
        tree.*member(CostTreeNeighbours{})=new unsigned int[4]{1,~0u,0,~0u};
        manager.m_goal->m_key=1;
        QTSearchNode parent(0,0);parent.m_position={0,0,0};parent.m_g=.91f;
        unsigned different=0;
        for(unsigned i=0;i<128;++i) {
            volatile float goalX=.13f+i*.137f,goalY=.37f,goalZ=.91f,cost=.37f;
            manager.m_goal->m_position={goalX,goalY,goalZ};
            const Vec3 midpoint={.13f*.5f,.37f*.5f,.91f*.5f};
            const long double first=rootPlus(midpoint,parent.m_position,0);
            const long double last=rootPlus(manager.m_goal->m_position,midpoint,0);
            volatile float previous=parent.m_g;float g,f;
            // 002FF8E8 stores g; 002FF998..002FF99B adds that stored g
            // to the raw material-weighted remaining root before storing f.
            __asm__ volatile("fldt %2; fmuls %4; fadds %5; fstps %0; "
                "fldt %3; fmuls %4; fadds %0; fstps %1"
                :"=&m"(g),"=m"(f):"m"(first),"m"(last),"m"(cost),"m"(previous):"st");
            unsigned short edge=0;nodeStatus::Status status=nodeStatus::kInvalid;
            auto* neighbour=manager.getNeighbourOfNode(&parent,edge,status);
            equal("002FF8E8 production neighbour g",neighbour->m_g,g);
            equal("002FF99B production neighbour goal f",neighbour->m_f,f);
            equal("002FF99E goal status",status,nodeStatus::kGoal);
            volatile float oldRemaining=static_cast<float>(last*cost),oldF=oldRemaining+g;
            different+=oldF!=f;
            manager.recycleNode(neighbour);
        }
        equal("002FF99B corpus distinguishes narrowed cost return",different>0,true);
    } else if(block==73) {
        tree.*member(CostTreeNeighbours{})=new unsigned int[4]{1,~0u,0,~0u};
        vertices[0]=vertices[1]={0,0,0};
        volatile float goalX=0x1.fffffep-2f,goalZ=.00015f;
        manager.m_goal->m_position={goalX,0,goalZ};
        QTSearchNode parent(0,0),existing(1,3);parent.m_position={0,0,0};parent.m_g=0;
        existing.m_parent=&parent;existing.m_f=1;
        equal("002FFD54 live heuristic plus half accepts route",manager.updateNode(&parent,&existing,100),true);
        equal("002FFD6E accepted f stores float",existing.m_f,.5f);
        equal("002FFD74 accepted g",existing.m_g,0.f);
        equal("002FFD7A parent",existing.m_parent==&parent,true);
        equal("002FFD85 depth",existing.m_depth,1);
    } else if(block==68) {
        const Vec3 entry={.13f,.37f,.91f};
        equal("003000E9 live mesh heuristic",manager.calculateHeuristicCost(.13f,entry),rootPlus(goal.m_position,entry,.13f));
        Vec3 midpoint;vertices[0].x=vertices[1].x=std::numeric_limits<float>::max();
        manager.calculateEntryPoint(midpoint,0,&goal);
        equal("0030053F midpoint stores after halving",midpoint.x,std::numeric_limits<float>::max());
        equal("00300543 midpoint Y",midpoint.y,.37f*.5f);
        equal("00300546 midpoint Z",midpoint.z,.91f*.5f);
    } else {
        const Vec3 start={0,0,0},end={.13f,.37f,.91f};
        const long double root=rootPlus(end,start,0);volatile float cost=.37f;long double expected;
        __asm__ volatile("fldt %1; fmuls %2; fstpt %0":"=m"(expected):"m"(root),"m"(cost):"st");
        equal("002FFED7 live material-weighted root",manager.calculateCostBetweenPolygons(0,start,0,end),expected);
        QTSearchNode from(0,0),to(0,0);from.m_position=start;from.m_g=.91f;
        volatile float previous=.91f;long double accumulated;
        __asm__ volatile("fldt %1; fadds %2; fstpt %0":"=m"(accumulated):"m"(expected),"m"(previous):"st");
        equal("002FFDF9 live positive cost accumulation",manager.calculateCost(&from,&to,end),accumulated);
        materials.setMaterialCost(1,std::numeric_limits<float>::quiet_NaN());
        equal("002FFE71 unordered material rejects route",manager.calculateCostBetweenPolygons(0,start,0,end),-1.f);
    }
}
}
