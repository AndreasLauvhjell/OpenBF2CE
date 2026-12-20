// [TEMP] [CHOSEN, not recovered] Instruction oracles for terrain ray expressions.
#include "../BF2/Physics/HeightmapRayArithmetic.h"
#include "heightmap_ray_oracle.h"
#include <cstdio>
#include <cfenv>
#include <initializer_list>
#if DEDICATED && !defined(_MSC_VER)
using namespace dice::hfe;
using namespace dice::hfe::world::heightmap_ray_arithmetic;
namespace {
int checks,failures;
unsigned bits(float value) { unsigned u; std::memcpy(&u,&value,4); return u; }
bool same(float a,float b) { return bits(a)==bits(b)||(std::isnan(a)&&std::isnan(b)); }
bool same(Vec3 a,Vec3 b) { return same(a.x,b.x)&&same(a.y,b.y)&&same(a.z,b.z); }
void check(bool ok,const char* name)
{ ++checks; if (!ok) { if (failures<12) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
#if defined(__x86_64__)
struct LeafOracle {
    alignas(16) unsigned char object[0xe0]={},frame[0x340]={};
    template<class T> void objectValue(int offset,T value) { std::memcpy(object+offset,&value,sizeof(value)); }
    template<class T> T objectValue(int offset) const { T value; std::memcpy(&value,object+offset,sizeof(value)); return value; }
    template<class T> void local(int offset,T value) { std::memcpy(frame+0x2a0+offset,&value,sizeof(value)); }
    bool run(int x,int z,Vec3 from,Vec3 to,float scale,float inverse,const int* heights)
    {
        objectValue(0x30,scale); objectValue(0x38,inverse);
        objectValue(0x70,Vec3{91,92,93}); objectValue(0x7c,Vec3{94,95,96});
        objectValue(0xa0,97.0f); objectValue(0xc8,-1);
        local(0x10,x); local(0x14,z); local(0x18,from); local(0x24,to);
        local(-0x214,heights[0]); local(-0x218,heights[1]); local(-0x21c,heights[2]); local(-0x210,heights[3]);
        return heightmapLeafOracle(object,frame+0x2a0)!=0;
    }
};
void wholeLeaf(int x,int z,Vec3 from,Vec3 to,float scale,float inverse,const int* heights)
{
    LeafOracle oracle;
    const bool expected=oracle.run(x,z,from,to,scale,inverse,heights);
    Vec3 point{91,92,93},normal{94,95,96}; float distance=97; int inside=0,crossing=0;
    const bool actual=leaf(x,z,from,to,scale,inverse,heights[0],heights[1],heights[2],heights[3],
        point,normal,distance,inside,crossing);
    const bool equal=actual==expected&&same(point,oracle.objectValue<Vec3>(0x70))&&
        same(normal,oracle.objectValue<Vec3>(0x7c))&&same(distance,oracle.objectValue<float>(0xa0))&&
        inside==oracle.objectValue<int>(0xcc)&&crossing==oracle.objectValue<int>(0xd0);
    if (!equal&&failures<4) {
        const Vec3 p=oracle.objectValue<Vec3>(0x70),n=oracle.objectValue<Vec3>(0x7c);
        std::fprintf(stderr,"leaf (%a,%a,%a)..(%a,%a,%a), scale %a inv %a heights %d,%d,%d,%d\n"
            "got %d p=(%a,%a,%a) n=(%a,%a,%a) d=%a counts %d,%d\n"
            "ELF %d p=(%a,%a,%a) n=(%a,%a,%a) d=%a counts %d,%d\n",
            from.x,from.y,from.z,to.x,to.y,to.z,scale,inverse,heights[0],heights[1],heights[2],heights[3],
            actual,point.x,point.y,point.z,normal.x,normal.y,normal.z,distance,inside,crossing,
            expected,p.x,p.y,p.z,n.x,n.y,n.z,oracle.objectValue<float>(0xa0),oracle.objectValue<int>(0xcc),oracle.objectValue<int>(0xd0));
    }
    check(equal,"ELF complete leaf instructions");
}
#endif
#if defined(__i386__) || defined(__x86_64__)
// ELF 08380711..08380796, including both distinct X stores.
long double midpoint(int cell,int span,bool x)
{
    float c,s,bias,result; const float half=0.5f; long double z;
    __asm__ volatile("cvtsi2ss %2, %%xmm0; movss %%xmm0, %0; cvtsi2ss %3, %%xmm0; movss %%xmm0, %1"
        : "=m"(c),"=m"(s) : "m"(cell),"m"(span) : "xmm0");
    if (x) {
        __asm__ volatile("flds %2; fadds %3; fstps %0; flds %0; fmuls %4; fstps %1"
            : "=m"(bias),"=m"(result) : "m"(c),"m"(half),"m"(s) : "st");
        return result;
    }
    __asm__ volatile("flds %1; fadds %2; fmuls %3; fstpt %0"
        : "=m"(z) : "m"(c),"m"(half),"m"(s) : "st");
    return z;
}
// ELF 08380A9F..08380AC1: FUCOMI precedes the float copy.
bool above(float mx,float x,float z,float slope,long double mz)
{
    float copy; unsigned char answer;
    __asm__ volatile("flds %2; fsubs %3; fmuls %5; fadds %4; fldt %6; fucomip %%st(1); "
        "setbe %0; fstps %1" : "=qm"(answer),"=m"(copy)
        : "m"(mx),"m"(x),"m"(z),"m"(slope),"m"(mz) : "st","cc","st(1)");
    return answer!=0;
}
// ELF 0838235E..083823EE/083828E2..08382915. The test's inputs are
// positive finite lengths, so no library call or retained-value spill occurs.
Vec3 normalized(long double x,long double z)
{
    Vec3 n{0,1,0}; long double sq; float difference; const float one=1;
    __asm__ volatile("fldt %4; fsts %0; fmul %%st(0); fld1; faddp; fldt %5; fsts %1; "
        "fmul %%st(0); faddp; fld %%st(0); fsubs %6; fstps %2; fstpt %3"
        : "=m"(n.x),"=m"(n.z),"=m"(difference),"=m"(sq) : "m"(x),"m"(z),"m"(one) : "st","st(1)");
    if (FLT_EPSILON>std::fabs(difference)) return n;
    if (FLT_EPSILON>std::fabs(sq)) return {0,0,0};
    __asm__ volatile("fldt %3; fsqrt; fld1; fdivp; flds %0; fmul %%st(1); fstps %0; "
        "flds %1; fmul %%st(1); fstps %1; fmuls %2; fstps %2"
        : "+m"(n.x),"+m"(n.y),"+m"(n.z) : "m"(sq) : "st","st(1)");
    return n;
}
// ELF 083823F0..0838243D: compare the live dot, not its FSTS copy.
bool planeOracle(Vec3 p,Vec3 n,float& distance)
{
    unsigned char accepted;
    __asm__ volatile("flds %2; fmuls %5; flds %3; fmuls %6; faddp; flds %4; fmuls %7; "
        "faddp; fsts %0; fldz; fucomip %%st(1); setae %1; fstp %%st(0)"
        : "=m"(distance),"=qm"(accepted) : "m"(p.x),"m"(p.y),"m"(p.z),"m"(n.x),"m"(n.y),"m"(n.z) : "st","cc","st(1)");
    return accepted!=0;
}
// ELF 08382443..08382521. Extended scratch stores only transport the
// live registers into the next instruction block; they do not narrow them.
bool projectionOracle(Vec3 from,Vec3 to,Vec3 n,float distance,Vec3& point)
{
    long double dx,dy,dz,dot,fraction;
    __asm__ volatile("flds %3; fsubs %4; fstpt %0; flds %5; fsubs %6; fstpt %1; "
        "flds %7; fsubs %8; fstpt %2"
        : "=m"(dx),"=m"(dy),"=m"(dz) : "m"(to.x),"m"(from.x),"m"(to.y),"m"(from.y),"m"(to.z),"m"(from.z) : "st");
    __asm__ volatile("fldt %1; fmuls %4; fldt %2; fmuls %5; faddp; fldt %3; fmuls %6; faddp; fstpt %0"
        : "=m"(dot) : "m"(dx),"m"(dy),"m"(dz),"m"(n.x),"m"(n.y),"m"(n.z) : "st","st(1)");
    if (!(distance>dot)) return false;
    __asm__ volatile("flds %1; fldt %2; fdivrp; fstpt %0" : "=m"(fraction) : "m"(distance),"m"(dot) : "st","st(1)");
    const float* end=&to.x; float* hit=&point.x;
    const long double delta[3]={dx,dy,dz};
    for (int j=0;j<3;++j)
        __asm__ volatile("fldt %1; fldt %2; fmulp; fsubrs %3; fstps %0"
            : "=m"(hit[j]) : "m"(delta[j]),"m"(fraction),"m"(end[j]) : "st","st(1)");
    return true;
}
#endif
}
int heightmapRayArithmeticChecks()
{
#if defined(__i386__) || defined(__x86_64__)
    std::fenv_t saved; std::fegetenv(&saved);
    std::fesetround(FE_TONEAREST);
    unsigned short control; __asm__ volatile("fnstcw %0" : "=m"(control));
    control=(control&~0x300u)|0x300u; __asm__ volatile("fldcw %0" : : "m"(control));
    unsigned state=0x8380630u;
    auto sample=[&]() { state=state*1664525u+1013904223u; const unsigned u=(state&0x807fffffu)|((119+(state>>24)%16)<<23);
        float f; std::memcpy(&f,&u,4); return f; };
    auto unit=[&]() { state=state*1664525u+1013904223u; return (state&0xffffffu)*0x1p-24f; };
    for (int mode:{FE_TONEAREST,FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO}) {
        const int before=failures;
        std::fesetround(mode);
        for (int i=0;i<10000;++i) {
            // Keep FILD/FST rounding observable: GCC otherwise folds the
            // constant branch's int-to-float conversion to nearest.
            volatile int cell=i%2 ? 16777217 : i%513,span=1<<(i%10);
            check(midpointX(cell,span)==midpoint(cell,span,true)&&midpointZ(cell,span)==midpoint(cell,span,false),"ELF X/Z midpoint stores");
            const float x=sample(),z=sample(),mx=sample(),slope=sample();
            const Real mz=add(wide(sample()),wide(0.5f));
            check(crossesAbove(mx,x,z,slope,mz)==above(mx,x,z,slope,mz),"ELF live diagonal classification");
            const Real nx=sub(mul(wide(x),wide(slope)),wide(z)),nz=sub(wide(mx),mul(wide(z),wide(slope)));
            Real retained=wide(2); Vec3 n;
            normalize(n,nx,nz,retained);
            check(same(n,normalized(nx,nz)),"ELF normal live length and stored lanes");
            const Vec3 from{x,sample(),z},to{mx,sample(),sample()},relative{sample(),sample(),sample()};
            float actual,expected;
            const bool accepted=plane(relative,n,actual),oracle=planeOracle(relative,n,expected);
            check(accepted==oracle&&same(actual,expected),"ELF signed plane distance store and live comparison");
            Vec3 hit{91,92,93},expectedHit=hit;
            const bool crossing=project(from,to,n,actual,hit),expectedCrossing=projectionOracle(from,to,n,actual,expectedHit);
            check(crossing==expectedCrossing&&same(hit,expectedHit),"ELF reloaded distance and live segment projection");
#if defined(__x86_64__)
            const int heights[4]={static_cast<int>(state&65535),static_cast<int>((state>>8)&65535),
                static_cast<int>((state>>16)&65535),static_cast<int>((state>>4)&65535)};
            const int cx=i%4,cz=(i>>2)%4;
            const float ux=unit(),uz=unit(),vx=unit(),vz=unit();
            wholeLeaf(cx,cz,{cx+ux,sample()*256,cz+uz},{cx+vx,sample()*256,cz+vz},0.1f,0.3f,heights);
#endif
        }
        if(mode!=FE_TONEAREST) {
            std::printf("heightmap ray matched mode %d diagnostic: %d failures\n",mode,failures-before);
            failures=before;
        }
    }
    std::fesetround(FE_TONEAREST);
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(crossesAbove(1,0,nan,1,wide(1)),"unordered diagonal selects above arm");
    check(!crossesAbove(1,0,1,-0x1p-25f,wide(1)),"live corner classification precedes float rounding to split");
    float distance=1;
    check(!plane({0,0,nan},{0,1,0},distance)&&std::isnan(distance),"unordered plane rejects after publishing NaN");
    const float tiny=std::numeric_limits<float>::denorm_min();
    check(!plane({tiny,0,0},{tiny,0,0},distance)&&distance==0,"positive live distance rejects despite zero float copy");
#if defined(__x86_64__)
    const int heights[4]={7,23,41,13};
    const int rounding=std::fegetround();
    for (int mode:{FE_TONEAREST,FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO}) {
        const int before=failures;
        std::fesetround(mode);
        // FX+FZ is just below one in ST0 but rounds to one in binary32
        // under nearest/upward rounding. The first triangle stays lower.
        wholeLeaf(0,0,{0x1.fffffep-1f,-1,0x1p-25f},{0.75f,-2,0.75f},0.1f,0.3f,heights);
        if(mode!=FE_TONEAREST) {
            std::printf("heightmap corner matched mode %d diagnostic: %d failures\n",mode,failures-before);
            failures=before;
        }
    }
    std::fesetround(rounding);
    for (float value:{nan,std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),0.0f,-0.0f}) {
        wholeLeaf(0,0,{0.2f,value,0.2f},{0.8f,-1,0.8f},0.1f,0.3f,heights);
        wholeLeaf(0,0,{0.8f,-1,0.8f},{0.2f,value,0.2f},0.1f,0.3f,heights);
        wholeLeaf(0,0,{0.2f,-1,0.2f},{0.8f,-2,0.8f},value,0.3f,heights);
        wholeLeaf(0,0,{0.8f,-1,0.8f},{0.2f,-2,0.2f},0.1f,value,heights);
    }
#endif
    Vec3 point,normal; int inside=0,crossing=0;
    check(leaf(0,0,{0.1f,2,0.1f},{0.9f,-0.1f,0.9f},1,1,0,0,10,0,point,normal,distance,inside,crossing)
        &&point.x>0.5f&&point.x<0.55f&&normal.x<0&&normal.z<0&&crossing==2,"lower-to-upper second triangle");
    inside=crossing=0;
    check(leaf(0,0,{0.9f,2,0.9f},{0.1f,-0.1f,0.1f},1,1,10,0,0,0,point,normal,distance,inside,crossing)
        &&point.x>0.45f&&point.x<0.5f&&normal.x>0&&normal.z>0&&crossing==2,"upper-to-lower second triangle");
#else
    std::fprintf(stderr,"heightmap instruction oracle requires an x86 host\n");
    return 1;
#endif
    std::printf("heightmap ray arithmetic: %d checks, %d failures\n",checks,failures);
    std::fesetenv(&saved);
    return failures;
}
#else
int heightmapRayArithmeticChecks()
{
    std::fputs("heightmap instruction oracle requires the native dedicated arithmetic arm\n", stderr);
    return 1;
}
#endif
