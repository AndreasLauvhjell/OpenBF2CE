// [TEMP] [CHOSEN, not recovered] Real heightmap traversal over an owned grid.
#include "heightmap_ray_state.h"
#include "fixture_blocks.h"
#include <cstdio>
#include <cmath>
using namespace dice::hfe;
namespace {
int checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
bool near(float a,float b) { return std::fabs(a-b)<0.00001f; }
void ray(retail_seam::HeightmapRayFixture& tile,Vec3 from,Vec3 to,bool expected,Vec3 expectedPoint,const char* name)
{
    Vec3 point{91,92,93},normal{94,95,96}; float distance=97; unsigned char material=98;
    const bool hit=tile.intersectRayInLocalCoords(from,to,point,distance,normal,material,false);
    check(hit==expected,name);
    if (expected) {
        check(near(point.x,expectedPoint.x)&&near(point.y,expectedPoint.y)&&near(point.z,expectedPoint.z),"hit point");
        check(normal.x==0&&normal.y==1&&normal.z==0&&material==19,"normal and material");
        check(distance<=0,"published plane distance");
    } else check(point.x==91&&point.y==92&&point.z==93&&normal.x==94&&distance==97&&material==98,"miss preserves outputs");
}
}
int fixture()
{
    unsigned short flat[25]; for (auto& h:flat) h=2;
    retail_seam::HeightmapRayFixture tile;
    tile.initialize(flat,8,{1,1,1});
    ray(tile,{-1.75f,5,-1.75f},{-1.5f,-1,-1.5f},true,{-1.625f,2,-1.625f},"first cell");
    // ELF 08380194..083802B7: keep the half-size addition and endpoint
    // differences live through each direct slope division. Traversal misses above the grid.
    Vec3 slopePoint,slopeNormal; float slopeDistance; unsigned char slopeMaterial;
    check(!tile.intersectRayInLocalCoords({0x1p-24f,10,0},{1,11,1},slopePoint,slopeDistance,
        slopeNormal,slopeMaterial,false),"slope setup above terrain");
    const auto slopes=tile.raySlopes();
    check(slopes.dzdx==0x1.000002p0f && slopes.dxdz==0x1.fffffep-1f &&
        slopes.dydx==0x1.000002p0f && slopes.dydz==1 && !slopes.zeroX && !slopes.zeroZ,
        "08380263 live endpoint slopes");
    ray(tile,{-1.75f,5,-1.75f},{1.75f,1,1.75f},true,{0.875f,2,0.875f},"several cells");
    ray(tile,{-1,5,-1},{1,-1,1},true,{0,2,0},"cell corner");
    ray(tile,{-0.75f,5,-1.75f},{-0.75f,-1,1.75f},true,{-0.75f,2,0},"zero X direction");
    ray(tile,{-1.75f,5,-0.75f},{1.75f,-1,-0.75f},true,{0,2,-0.75f},"zero Z direction");
    ray(tile,{-1.75f,1,-1.75f},{-1.5f,0,-1.5f},true,{-1.75f,2,-1.75f},"starts below terrain");
    ray(tile,{-1.75f,5,-1.75f},{1.75f,4,1.75f},false,{},"miss above terrain");
    ray(tile,{1.75f,5,1.75f},{-1.75f,1,-1.75f},true,{-0.875f,2,-0.875f},"reverse diagonal");
    ray(tile,{-1.75f,5,1.75f},{1.75f,1,-1.75f},true,{0.875f,2,-0.875f},"opposite diagonal");
    ray(tile,{1.75f,5,-1.75f},{-1.75f,1,1.75f},true,{-0.875f,2,0.875f},"reverse opposite diagonal");
    // Exact recorded slopes isolate the assigned traversal from the local
    // wrapper's separately tracked coordinate and slope arithmetic.
    tile.setRaySlopes(1,1,-4,-4,false,false);
    const bool direct=tile.intersectRay(0,0,0,0.25f,6,0.25f,3.75f,-8,3.75f,false);
    const auto state=tile.rayState();
    check(direct&&state.point.x==1.25f&&state.point.y==2&&state.point.z==1.25f
        &&state.normal.y==1&&state.distance==-3&&state.kind==-1,"direct traversal with recorded slopes");
    tile.setWater(3);
    Vec3 point,normal; float distance=0; unsigned char material=0;
    check(tile.intersectRayInLocalCoords({-1.75f,1,-1.75f},{-1.5f,5,-1.5f},point,distance,normal,material,true)
        &&point.y==3&&normal.y==1&&material==1,"water-only upward crossing");
    for (auto& h:flat) h=32769;
    retail_seam::HeightmapRayFixture word;
    word.initialize(flat,16,{1,1,1});
    ray(word,{-1.75f,40000,-1.75f},{-1.75f,30000,-1.75f},true,{-1.75f,32769,-1.75f},"unsigned word heights");
    std::printf("heightmap ray fixture: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
int main(int argc,char** argv)
{
#if !defined(_WIN32)
    return retail_seam::runFixtureBlocks(argc,argv,"heightmap ray fixture",{{"replay",[]{fixture();}}},checks,failures);
#else
    return fixture();
#endif
}
