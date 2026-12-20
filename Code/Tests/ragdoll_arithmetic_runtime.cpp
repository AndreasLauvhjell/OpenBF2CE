// [TEMP] [CHOSEN, not recovered] Ragdoll pair solver against the ELF's x87 stores.
#if DEDICATED && !defined(_MSC_VER)
#include "../BF2/Animation/BoneAnimation/RagDollConstraintArithmetic.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
using namespace dice::anim::constraint_arithmetic;
namespace {
int checks,failures;
void check(bool ok,const char* label)
{ ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",label); } }
bool same(float a,float b) { return std::memcmp(&a,&b,4)==0 || (std::isnan(a)&&std::isnan(b)); }
#if defined(__i386__) || defined(__x86_64__)
// ELF 08343C2E..08343C74 / 08343C90..08343CD2: the Y/Z product spill is load-bearing.
float moved(float position,float delta,long double factor,long double inverse,bool spill,bool subtract)
{
    long double product; float saved,result;
    __asm__ volatile("flds %1; fldt %2; fmulp; fldt %3; fmulp; fstpt %0"
        : "=m"(product) : "m"(delta),"m"(factor),"m"(inverse) : "st","st(1)");
    if (spill) {
        __asm__ volatile("fldt %1; fstps %0" : "=m"(saved) : "m"(product) : "st");
        product=saved;
    }
    if (subtract) {
        __asm__ volatile("fldt %1; fsubrs %2; fstps %0" : "=m"(result) : "m"(product),"m"(position) : "st");
    } else {
        __asm__ volatile("fldt %1; fadds %2; fstps %0" : "=m"(result) : "m"(product),"m"(position) : "st");
    }
    return result;
}
unsigned seed=0x8343bf0u;
// ELF 08344F63..08344FD0: keep each subtraction/addition in an x87 register.
long double dihedralLane(float a,float b,float c,float d)
{
    long double result;
    __asm__ volatile("flds %4; fsubs %3; fadds %2; fsubs %1; fstpt %0"
        : "=m"(result) : "m"(a),"m"(b),"m"(c),"m"(d) : "st");
    return result;
}
long double length(long double x,long double y,long double z)
{
    long double result;
    __asm__ volatile("fldt %2; fmul %%st,%%st; fldt %1; fmul %%st,%%st; faddp; fldt %3; fmul %%st,%%st; faddp; fsqrt; fstpt %0"
        : "=m"(result) : "m"(x),"m"(y),"m"(z) : "st","st(1)");
    return result;
}
// ELF 083432DB..08343350: no hit-position spill before subtracting the radius.
float hitLane(float end,float normal,float along,float radius,float direction)
{
    float result;
    __asm__ volatile("flds %2; fmuls %3; fsubrs %1; flds %4; fmuls %5; fsubrp; fstps %0"
        : "=m"(result) : "m"(end),"m"(normal),"m"(along),"m"(radius),"m"(direction) : "st","st(1)");
    return result;
}
float sample()
{
    seed=seed*1664525u+1013904223u;
    const unsigned raw=(seed&0x807fffffu)|((116+(seed>>24)%22)<<23);
    float value; std::memcpy(&value,&raw,4); return value;
}
#endif
}
int main()
{
#if defined(__i386__) || defined(__x86_64__)
    for (int i=0;i<4000;++i) {
        const Vec3 position{sample(),sample(),sample()},delta{sample(),sample(),sample()};
        const long double f=sample(),inverse=sample();
        for (bool subtract : {false,true}) {
            Vec3 actual=position;
            move(actual,delta,f,inverse,subtract);
            check(same(actual.x,moved(position.x,delta.x,f,inverse,false,subtract))&&
                same(actual.y,moved(position.y,delta.y,f,inverse,true,subtract))&&
                same(actual.z,moved(position.z,delta.z,f,inverse,true,subtract)),"08343C63..08343CD2 position stores");
        }
        const Vec3 third{sample(),sample(),sample()},fourth{sample(),sample(),sample()};
        const long double x=dihedralLane(position.x,delta.x,third.x,fourth.x);
        const long double y=dihedralLane(position.y,delta.y,third.y,fourth.y);
        const long double z=dihedralLane(position.z,delta.z,third.z,fourth.z);
        const auto w=dihedral(position,delta,third,fourth);
        check(same(w.delta.x,float(x))&&same(w.delta.y,float(y))&&same(w.delta.z,float(z))&&w.length==length(x,y,z),"08344FD0 live dihedral length");
        const float along=sample(),radius=sample();
        const auto hit=collisionPosition(position,delta,along,radius,third);
        check(same(hit.x,hitLane(position.x,delta.x,along,radius,third.x))&&
            same(hit.y,hitLane(position.y,delta.y,along,radius,third.y))&&
            same(hit.z,hitLane(position.z,delta.z,along,radius,third.z)),"08343347 collision position has no intermediate float store");
    }
    const auto p=pair({0,0,0},{3,4,0});
    check(p.length==wide(5)&&p.delta.x==3&&p.delta.y==4,"08343BC1 live difference length");
    check(factor(p.length,1,wide(1),wide(1))==div(wide(4),wide(10)),"08343C15 live correction factor");
    const auto invalid=pair({0,0,0},{std::numeric_limits<float>::quiet_NaN(),0,0});
    check(!greaterEqual(wide(0.0001f),invalid.length),"08343BDB unordered length enters distance solver");
    const auto idle=motion({0,2,0},{0,2,0},2,true);
    check(idle.start.y==3&&idle.end.y==0&&idle.normal.y==-1,"08343580..0834379B degenerate terrain sweep");
    const auto roundedStart=motion({0,33554432,0},{0,33554432,0},2,false);
    check(roundedStart.direction.y==0&&roundedStart.sweep.y==0,"08342FE8 direction reload observes rounded fallback start");
    Vec3 water{1,2,3}; waterMove(water,12);
    check(same(water.y,2.1f)&&water.x==1&&water.z==3,"083438F8 water Y product spills before addition");
    Real inverse=div(wide(1),wide(3)),sum=add(inverse,inverse);
    rootAcross(wide(std::numeric_limits<float>::quiet_NaN()),&inverse,&sum);
    check(inverse==wide(float(1.0f/3.0f))&&sum==wide(float(2.0L/3.0L)),"083448BB..083448CB sqrtf fallback spills live masses and sum independently");
    Vec3 a{3,4,5},b{6,7,8},c{9,10,11},d{12,13,14};
    capsuleMove(a,b,c,d,{1,2,3},-4);
    check(a.x==4&&a.y==6&&a.z==8&&b.x==7&&b.y==9&&b.z==11&&c.x==8&&c.y==8&&c.z==8&&d.x==11&&d.y==11&&d.z==11,"08342357..08342422 capsule quarter-penetration stores");
    a={-1,0,0}; b={0,0,0};
    legMove(a,b,{1,0,0},add(wide(1),wide(0.0000000298023223876953125f)),false);
    check(a.x==0.0000000298023223876953125f&&b.x==-1,"08344D14..08344D64 first leg X stays live; second reloads its float copy");
    const auto legNormal=normalised({wide(3),wide(4),wide(0)},false);
    check(legNormal.x==0.6f&&legNormal.y==0.8f&&legNormal.z==0,"08344E47..08344E72 leg-side normalization stores");
    check(-dot({1,1,1},{1,-0.0000000298023223876953125f,-1})==wide(0.0000000298023223876953125f),"083421EA..08342206 impact dot retains cancellation residual");
#else
    return 77;
#endif
    std::printf("ragdoll arithmetic: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
#else
// This instruction check covers the native dedicated arithmetic arm only.
int main() { return 77; }
#endif
