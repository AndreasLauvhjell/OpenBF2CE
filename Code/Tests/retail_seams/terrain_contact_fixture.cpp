// [TEMP] [CHOSEN, not recovered] Real virtual query dispatch with recorded sample answers.
#include "terrain_contact_state.h"
#include "fixture_blocks.h"
#include "soldier_resolution_state.h"
#include <cstdio>
#include <cfenv>
#include <vector>
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
struct Query { int kind,x,z; };
struct Samples {
    std::vector<Query> calls;
    static int height(void* p,int x,int z)
    {
        auto& self=*static_cast<Samples*>(p);
        self.calls.push_back({1,x,z});
        // The NaN-coordinate case checks the query index, not a height at INT_MIN.
        if (x==std::numeric_limits<int>::min() || z==std::numeric_limits<int>::min()) return 0;
        return 4+4*x+8*z;
    }
    static unsigned char material(void* p,int x,int z)
    {
        static_cast<Samples*>(p)->calls.push_back({0,x,z});
        return 19;
    }
};
}
int fixture()
{
    Samples samples;
    retail_seam::TerrainContactFixture tile;
    // ELF 083830C0..083831BF: Y, split axis, then remaining axis; unordered
    // epsilon test succeeds. The slope products consume the unrounded delta.
    tile.setRaySlopes(2,3,4,5,false,false);
    float sx,sy,sz;
    check(tile.splitVerticalRay(1,2,3,7,sx,sy,sz) && sx==13 && sy==22 && sz==7,
          "083830D1..0838313F vertical split stores");
    check(tile.splitHorizontalRay(1,2,3,7,sx,sy,sz) && sx==7 && sy==26 && sz==15,
          "08383151..083831BF horizontal split stores");
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(tile.splitVerticalRay(1,2,3,nan,sx,sy,sz) && std::isnan(sx) && std::isnan(sy) && std::isnan(sz),
          "08383130..0838313A unordered vertical test");
    tile.setRaySlopes(2,3,4,5,true,true);
    check(tile.splitHorizontalRay(1,2,3,nan,sx,sy,sz) && std::isnan(sx) && std::isnan(sy) && sz==3,
          "08383168/083831B0 unordered horizontal test and zero-Z flag");
    tile.context=&samples; tile.sample=Samples::height; tile.material=Samples::material;
    tile.setQueryState(8,-4,{1,0.1f,1},{1,10,1},false);
    IHeightmap* query=&tile;
    // ELF 08384AD3..08384B69 scales only the half size, leaving the
    // world-space position outside the product.
    tile.setSize(8,10);
    tile.setQueryState(8,-4,{2,3,4},{.5f,1.0f/3,.25f},false);
    check(query->getLowBoundaryX()==0 && query->getHighBoundaryX()==16 &&
          query->getLowBoundaryZ()==-24 && query->getHighBoundaryZ()==16,"08384AD9..08384B69 boundary order");
#if DEDICATED && !defined(_MSC_VER)
    tile.setSize(2,2); tile.setQueryState(1,1,{.1f,1,.1f},{10,1,10},false);
    const auto boundary=query->getHighBoundaryX();
    check(boundary==bf2x87::add(bf2x87::wide(1),bf2x87::wide(.1f)) &&
        boundary!=bf2x87::wide(bf2x87::store(boundary)),"08384B09 live virtual boundary return");
#endif
    tile.setQueryState(8,-4,{1,.1f,1},{1,10,1},false);
    samples.calls.clear();
    Vec3 square[4]; bool flipped=false;
    // ELF 0837FF44 / 083800BD: diagonal selection and 00/10/01/11 sampling.
    tile.getSquareInLocalCoords(.25f,.25f,square,flipped);
    check(flipped && square[0].x==0 && square[1].x==1 && square[2].z==1 && square[3].x==1 && square[3].z==1,
        "083800BD square coordinates");
    check(samples.calls.size()==4 && samples.calls[0].x==0 && samples.calls[0].z==0 &&
        samples.calls[1].x==1 && samples.calls[1].z==0 && samples.calls[2].x==0 && samples.calls[2].z==1 &&
        samples.calls[3].x==1 && samples.calls[3].z==1,"0837FF79..0838008D square sample order");
    samples.calls.clear();
    Vec3 normal; unsigned char material=0;
    tile.setQueryState(0,0,{1,1,1},{1,1,1},false);
    samples.calls.clear();
    tile.getNormalInLocalCoords(.25f,.25f,normal);
    check(std::fabs(normal.x+4.0f/9)<0.000001f && std::fabs(normal.y-1.0f/9)<0.000001f &&
          std::fabs(normal.z+8.0f/9)<0.000001f,"0837F287..0837F397 stored face slopes and normalization");
    check(samples.calls.size()==3 && samples.calls[0].x==1 && samples.calls[0].z==0 &&
          samples.calls[1].x==0 && samples.calls[1].z==1 && samples.calls[2].x==0 && samples.calls[2].z==0,
          "0837F1EE/0837F222/0837F281 face-normal sample order");
    samples.calls.clear();
    Vec3 tri[3];
    tile.getTriangleAndNormalAndMaterialInLocalCoords(.75f,.75f,normal,tri[0],tri[1],tri[2],material);
    check(material==19 && tri[0].x==0 && tri[0].z==1 && tri[1].x==1 && tri[1].z==0 &&
          tri[2].x==1 && tri[2].z==1 && normal.y>0,"0837FCD6..0837FDEA upper triangle vertices");
    check(samples.calls.size()==4 && samples.calls[0].kind==0 && samples.calls[1].x==0 &&
          samples.calls[1].z==1 && samples.calls[2].x==1 && samples.calls[2].z==0 &&
          samples.calls[3].x==1 && samples.calls[3].z==1,"0837FA2E/0837FCFB/0837FD6E/0837FDCE triangle sample order");
    samples.calls.clear();
    tile.getPhongInterpolation(.25f,.75f,normal);
    check(samples.calls.size()==12 && std::fabs(normal.x+4.0f/9)<0.000001f &&
          std::fabs(normal.y-1.0f/9)<0.000001f && std::fabs(normal.z+8.0f/9)<0.000001f,
          "08384259..083842B4 four unconditional Phong helpers");
    samples.calls.clear();
    // ELF 08383FFC/08384020/08384056 samples 00/10/01 and normalizes
    // their forward-difference normal (-4,1,-8), whose length is nine.
    tile.internalPhongGetNormal(0,0,normal);
    check(std::fabs(normal.x+4.0f/9)<0.000001f && std::fabs(normal.y-1.0f/9)<0.000001f &&
        std::fabs(normal.z+8.0f/9)<0.000001f,"08384140 forward difference normal");
    check(samples.calls.size()==3 && samples.calls[0].x==0 && samples.calls[0].z==0 &&
        samples.calls[1].x==1 && samples.calls[1].z==0 && samples.calls[2].x==0 && samples.calls[2].z==1,
        "08384056 normal sample order");
    tile.setQueryState(8,-4,{1,.1f,1},{1,10,1},false);
    samples.calls.clear();
    // ELF 0837F651..0837F733: lower triangle 4 + .25*4 + .25*8, then live * scaleY.
    const auto local=query->getHeightAndNormalInLocalCoords(.25f,.25f,normal,material);
#if DEDICATED && !defined(_MSC_VER)
    check(local==bf2x87::mul(bf2x87::wide(7),bf2x87::wide(0.1f)),"0837F733 live return");
    check(local!=bf2x87::wide(bf2x87::store(local)),"return retains more than binary32");
#endif
    check(material==19,"0837F5A4 material");
    check(samples.calls.size()==4 && samples.calls[0].kind==0 && samples.calls[0].x==0
        && samples.calls[1].x==1 && samples.calls[1].z==0
        && samples.calls[2].x==0 && samples.calls[2].z==1
        && samples.calls[3].x==0 && samples.calls[3].z==0,"0837F594..0837F64B query order");
    samples.calls.clear();
    const auto world=query->getHeightAndNormalInWorldCoords(8.25f,-3.75f,normal,material);
    check(world==local,"0837F98A virtual world forwarding");
    const auto upper=query->getHeightAndNormalInLocalCoords(.75f,.75f,normal,material);
#if DEDICATED && !defined(_MSC_VER)
    check(upper==bf2x87::mul(bf2x87::wide(13),bf2x87::wide(0.1f)),"0837F7E9 upper triangle");
#endif
    check(samples.calls.back().x==1&&samples.calls.back().z==1,"0837F7E3 upper sample");
    // ELF 0837F57B..0837F5C2: FLOORF followed by CVTTSS2SI on negative grid coordinates.
    samples.calls.clear();
    query->getHeightAndNormalInLocalCoords(-.25f,-.25f,normal,material);
    check(samples.calls.front().x==-1&&samples.calls.front().z==-1,"negative grid floor");
    const int old=retail_seam::exchangeSoldierBoxPrefilter(0);
    check(retail_seam::exchangeSoldierBoxPrefilter(old)==0,"box filter tuning restoration");
    check(retail_seam::soldierResolutionObjects().empty()&&retail_seam::soldierResolutionCandidates().empty(),"candidate vector access");
    // ELF 0837ED2F/0837ED5D/0837EDA3: scalar lower-triangle sample order.
    samples.calls.clear();
    const auto scalar=query->getHeightInLocalCoords(.25f,.25f);
#if DEDICATED && !defined(_MSC_VER)
    check(scalar==bf2x87::mul(bf2x87::wide(7),bf2x87::wide(0.1f)),"0837EDD0..0837EDE5 scalar live sum and scale");
    check(scalar!=bf2x87::wide(bf2x87::store(scalar)),"scalar return remains extended");
#endif
    check(samples.calls.size()==3 && samples.calls[0].x==0 && samples.calls[0].z==0 &&
          samples.calls[1].x==0 && samples.calls[1].z==1 && samples.calls[2].x==1 && samples.calls[2].z==0,
          "0837ED2F..0837EDA3 scalar lower sample order");
    check(query->getHeightInWorldCoords(8.25f,-3.75f)==scalar,"0837EFE0 scalar world carrier");
    check(query->getHeightInWorldCoords(Vec3{8.25f,99,-3.75f})==scalar,"0837F060 vector world carrier");
    samples.calls.clear();
    query->getHeightInLocalCoords(0,0);
    check(samples.calls.size()==1 && samples.calls[0].x==0 && samples.calls[0].z==0,"0837EFA6 scalar exact corner");
    samples.calls.clear();
    query->getHeightInLocalCoords(.75f,.75f);
    check(samples.calls.size()==3 && samples.calls[0].x==1 && samples.calls[0].z==1 &&
          samples.calls[1].x==1 && samples.calls[1].z==0 && samples.calls[2].x==0 && samples.calls[2].z==1,
          "0837EE1B..0837EE97 scalar upper sample order");
    samples.calls.clear();
    query->getHeightInLocalCoords(std::numeric_limits<float>::quiet_NaN(),0);
    check(samples.calls.size()==1 && samples.calls[0].x==std::numeric_limits<int>::min(),
          "0837EC7B/0837ECE3 unordered scalar uses CVTT indefinite and corner arm");
    // ELF 08384726..0838475F: round only after world subtraction times inverse scale.
    samples.calls.clear();
    tile.setQueryState(-16777216,0,{1,1,1},{1-0x1p-23f,1,1},false);
    check(query->getMaterialInWorldCoords(1,0)==19 && samples.calls.size()==1 &&
        samples.calls[0].x==16777215 && samples.calls[0].z==0,"0838472F live material coordinate product");
    samples.calls.clear();
    query->getMaterialInWorldCoords(nan,0);
    check(samples.calls.size()==1 && samples.calls[0].x==std::numeric_limits<int>::min(),
        "08384737 invalid material coordinate conversion");
    tile.setSize(3,3);
    tile.setQueryState(0,0,{1,1,1},{1,1,1},false);
    samples.calls.clear();
    float low=0,high=0;
    // ELF 0837EBC0..0837EC29: exclusive upper bounds, direct grid getter dispatch.
    tile.getMinMaxHeightInLocalCoords(0,0,1,1,low,high);
    check(low==4 && high==4 && samples.calls.size()==1 && samples.calls[0].x==0 &&
        samples.calls[0].z==0,"0837EA60 min/max rectangle and sample order");
    const int rounding=std::fegetround();
    std::fesetround(FE_DOWNWARD);
    tile.setQueryState(0,0,{1,-1,1},{1,-1,1},false);
    // ELF 0837EBD7..0837EBE3: UINT_MAX is exact at FILD, then multiplied by -1.
    tile.getMinMaxHeightInLocalCoords(0,0,0,0,low,high);
    check(low==-0x1p32f && high==0,"0837EBD7 exact unsigned empty-rectangle sentinel");
    std::fesetround(rounding);
    float water[16];
    for (float& value:water) value=256;
    tile.setWaterGrid(water);
    tile.setQueryState(0,0,{1,1,1},{1,1,1},false);
    tile.createWaterQuadTree();
    check(tile.waterTreeCell(1,0)==1 && tile.waterTreeCell(0,0)==1,
          "08383F35..08383F49 exact byte-unit water height is not incremented");
    for (float& value:water) value=257;
    tile.setWaterGrid(water); tile.createWaterQuadTree();
    check(tile.waterTreeCell(1,3)==2 && tile.waterTreeCell(0,0)==2,
          "08383F35 nonzero water-height low byte rounds upward");
    std::printf("terrain contact fixture: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
int main(int argc,char** argv)
{
#if !defined(_WIN32)
    return retail_seam::runFixtureBlocks(argc,argv,"terrain contact fixture",{{"replay",[]{fixture();}}},checks,failures);
#else
    return fixture();
#endif
}
