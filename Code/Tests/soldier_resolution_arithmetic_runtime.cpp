// [TEMP] [CHOSEN, not recovered] Instruction oracles; no engine services or sockets.
#include "../BF2/Physics/SoldierResolutionArithmetic.h"
#include "../BF2/Physics/TerrainContactArithmetic.h"
#include "../BF2/Physics/SoldierRayArithmetic.h"
#include "../BF2/Physics/RotationSoundArithmetic.h"
#include "../BF2/Math/SmoothingArithmetic.h"
#include "../BF2/Physics/RotationAxisArithmetic.h"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
#include <initializer_list>
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { if (failures<10) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
bool same(float a,float b)
{ unsigned x,y; std::memcpy(&x,&a,4); std::memcpy(&y,&b,4); return x==y || (std::isnan(a)&&std::isnan(b)); }
#if defined(__i386__) || defined(__x86_64__)
// ELF 083771DB..0837721C: no reload of FSTS bounce products.
float impulse(float speed,float elasticity,float modifier)
{
    float result;
    __asm__ volatile("flds %2; fld1; faddp; fmuls %1; fmuls %3; fstps %0"
        : "=m"(result) : "m"(speed),"m"(elasticity),"m"(modifier) : "st","st(1)");
    return result;
}
// ELF 08377920..08377965: FSTS copies do not replace live closing differences.
long double closing(const Vec3& a,const Vec3& b)
{
    long double result; float copy;
    __asm__ volatile("flds (%2); fsubs (%3); fsts %1; fmul %%st(0); "
        "flds 4(%2); fsubs 4(%3); fsts %1; fmul %%st(0); faddp; "
        "flds 8(%2); fsubs 8(%3); fsts %1; fmul %%st(0); faddp; fstpt %0"
        : "=m"(result),"=&m"(copy) : "r"(&a),"r"(&b) : "st","st(1)","memory");
    return result;
}
// ELF 083721AA..08372215. DE E1 is the original radius-sum minus travel.
float reach(const Vec3& a,const Vec3& b,float radius,float other,float dt)
{
    float result;
    __asm__ volatile("flds 4(%1); fsubs 4(%2); fmul %%st(0); "
        "flds (%1); fsubs (%2); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; fsqrt; "
        "fmuls %5; flds %3; fadds %4; .byte 0xde,0xe1; fmul %%st(0); fstps %0"
        : "=m"(result) : "r"(&a),"r"(&b),"m"(radius),"m"(other),"m"(dt) : "st","st(1)","memory");
    return result;
}
// ELF 081EAA30..081EAA50: the FSTS rotation copy is not reloaded.
float integrated(float rotation,float speed,float continuous,float dt)
{
    float result,copy;
    __asm__ volatile("flds %3; fmuls %5; fadds %2; fsts %1; flds %5; fmuls %4; faddp; fstps %0"
        : "=m"(result),"=m"(copy) : "m"(rotation),"m"(speed),"m"(continuous),"m"(dt) : "st","st(1)");
    return result;
}
// ELF 0837A0C9..0837A194: scale products and basis products remain live.
float footLane(float scale,const float* vertex,const float* matrix,int lane,float position)
{
    float result;
    const float x=matrix[lane],y=matrix[lane+4],z=matrix[lane+8];
    __asm__ volatile("flds %1; fmuls 4(%2); fmuls %4; flds %1; fmuls (%2); fmuls %3; faddp; "
        "flds %1; fmuls 8(%2); fmuls %5; faddp; fadds %6; fstps %0"
        : "=m"(result) : "m"(scale),"r"(vertex),"m"(x),"m"(y),"m"(z),"m"(position)
        : "st","st(1)","st(2)","memory");
    return result;
}
// ELF 083B9710..083B97BA, including both threshold selections and the live return.
long double smooth(float current,float target,float& velocity,float time,float dt)
{
    const float two=2,c0=0.47999999f,c1=0.235f,epsilon=0.000099999997f;
    long double result; float copy;
    __asm__ volatile("fld1; fldz; flds %7; fdivs %5; flds %6; fld %%st(1); flds %4; "
        "fxch %%st(2); fmul %%st(3); fld %%st(0); fmuls %8; fld %%st(1); fadd %%st(7); "
        "fxch; fmul %%st(2); faddp; fld %%st(1); fmuls %9; fmul %%st(2); fmulp %%st,%%st(2); "
        "flds %10; fxch; faddp %%st,%%st(2); fxch %%st(6); .byte 0xde,0xf1; "
        "flds %3; fsub %%st(3); fsts %2; flds %2; fabs; fxch %%st(7); "
        "fucomi %%st(7); fstp %%st(7); fcmovnbe %%st(5),%%st; flds %1; "
        "fxch %%st(3); fmul %%st(1); fadd %%st(3); fmuls %6; fmul %%st,%%st(5); "
        "fxch %%st(3); .byte 0xde,0xe5; fxch %%st(4); fmul %%st(1); fsts %1; fabs; "
        "fxch %%st(6); fucomip %%st(6); fstp %%st(5); jbe 1f; "
        "fxch %%st(3); fstps %1; jmp 2f; 1: fstp %%st(3); "
        "2: fxch; faddp %%st,%%st(2); fxch; fmulp %%st,%%st(2); faddp; fstpt %0"
        : "=m"(result),"+m"(velocity),"=&m"(copy)
        : "m"(current),"m"(target),"m"(time),"m"(dt),"m"(two),"m"(c0),"m"(c1),"m"(epsilon)
        : "st","st(1)","st(2)","st(3)","st(4)","st(5)","st(6)","st(7)","cc");
    return result;
}
// ELF 0837F651..0837F6B0: the interior lower triangle's height and normal.
long double lower(float x,float z,float h10,float h01,float base,float slope,Vec3& normal)
{
    long double height;
    __asm__ volatile("flds %5; fsubs %7; flds %6; fsubs %7; "
        "fld %%st(1); fmuls %3; fadds %7; fld %%st(1); fmuls %4; faddp; fstpt %0; "
        "fxch; fmuls %8; fchs; fstps %1; fmuls %8; fchs; fstps %2"
        : "=m"(height),"=m"(normal.x),"=m"(normal.z)
        : "m"(x),"m"(z),"m"(h10),"m"(h01),"m"(base),"m"(slope) : "st","st(1)","st(2)","st(3)");
    normal.y=1;
    return height;
}
// ELF 0837F7E9..0837F834: the upper triangle's complements remain live.
long double upper(float x,float z,float h10,float h01,float base,float slope,Vec3& normal)
{
    long double height;
    __asm__ volatile("flds %6; fsubs %7; flds %5; fsubs %7; "
        "fld1; fsubs %3; fmul %%st(2); fadds %7; "
        "fld1; fsubs %4; fmul %%st(2); faddp; fstpt %0; "
        "fxch; fmuls %8; fstps %1; fmuls %8; fstps %2"
        : "=m"(height),"=m"(normal.x),"=m"(normal.z)
        : "m"(x),"m"(z),"m"(h10),"m"(h01),"m"(base),"m"(slope) : "st","st(1)","st(2)","st(3)");
    normal.y=1;
    return height;
}
// ELF 0837F6CE..0837F767, finite nonzero normals; epsilon tests are separate cases.
Vec3 normalized(Vec3 normal)
{
    const float one=1;
    long double inverse;
    __asm__ volatile("flds %2; fmul %%st(0); flds %1; fmul %%st(0); faddp; "
        "flds %3; fmul %%st(0); faddp; fsqrt; fdivrs %4; fstpt %0"
        : "=m"(inverse) : "m"(normal.x),"m"(normal.y),"m"(normal.z),"m"(one) : "st","st(1)");
    float lanes[]={normal.x,normal.y,normal.z};
    for (float& lane:lanes)
        __asm__ volatile("fldt %1; fmuls %0; fstps %0" : "+m"(lane) : "m"(inverse) : "st");
    return {lanes[0],lanes[1],lanes[2]};
}
std::uint32_t state=0x8241007;
float sample()
{
    state=1664525u*state+1013904223u;
    return static_cast<float>(static_cast<std::int32_t>(state))/1048576.0f;
}
#endif
}
int main()
{
#if DEDICATED && !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
    for (int i=0;i<20000;++i) {
        const float speed=sample(),elasticity=sample(),modifier=sample();
        const Vec3 got=soldier_resolution_arithmetic::accumulatedImpulse({speed,speed,speed},elasticity,modifier);
        check(same(got.x,impulse(speed,elasticity,modifier)),"083771DB live impulse");
        const Vec3 velocity{speed,elasticity,modifier},otherVelocity{sample(),sample(),sample()};
        check(soldier_resolution_arithmetic::closingSquared(velocity,otherVelocity)==closing(velocity,otherVelocity),
            "08377920 live closing speed");
        check(same(bf2x87::store(rotation_axis_arithmetic::integrated(speed,elasticity,modifier,0.033333335f)),
            integrated(speed,elasticity,modifier,0.033333335f)),"081EAA30 live rotation integration");
        check(same(soldier_resolution_arithmetic::reachSquared(velocity,otherVelocity,1.25f,3.125f,0.033333335f),
            reach(velocity,otherVelocity,1.25f,3.125f,0.033333335f)),"083721AA live reach");
        float expectedVelocity=modifier,actualVelocity=modifier;
        const auto expectedStep=smooth(speed,elasticity,expectedVelocity,0.15f,0.033333335f);
        const auto actualStep=smoothing_arithmetic::step(speed,elasticity,&actualVelocity,0.15f,0.033333335f);
        check(actualStep==expectedStep && same(expectedVelocity,actualVelocity),"083B9710 smoothing spills and live return");
        const float h10=sample(),h01=sample(),base=sample(),slope=sample();
        const bool high=(i&1)!=0;
        const float x=high ? 0.81250006f : 0.12500001f,z=high ? 0.62500006f : 0.25000003f;
        Vec3 n,expected;
        const long double height=high ? upper(x,z,h10,h01,base,slope,expected) : lower(x,z,h10,h01,base,slope,expected);
        auto actual=terrain_contact_arithmetic::triangle(x,z,h10,h01,base,slope,n);
        check(actual==height,"0837F651/0837F7E9 live triangle height");
        check(same(n.x,expected.x)&&same(n.z,expected.z)&&n.y==1,"0837F6A0 normal stores");
        expected=normalized(n);
        terrain_contact_arithmetic::normalize(n,actual);
        check(same(n.x,expected.x)&&same(n.y,expected.y)&&same(n.z,expected.z),"0837F6CE live normal denominator");
    }
    for (int i=0;i<2000;++i) {
        float matrix[16]; for (float& lane:matrix) lane=sample();
        const float vertex[]={sample(),sample(),sample()},scale=sample();
        const Vec3 position{sample(),sample(),sample()};
        const Vec3 got=soldier_resolution_arithmetic::foot(matrix,vertex,scale,position);
        check(same(got.x,footLane(scale,vertex,matrix,0,position.x))
            &&same(got.y,footLane(scale,vertex,matrix,1,position.y))
            &&same(got.z,footLane(scale,vertex,matrix,2,position.z)),"0837A0C9 live terrain foot");
    }
    Vec3 n;
    auto h=terrain_contact_arithmetic::triangle(0,0,5,7,3,2,n);
    check(h==3 && n.x==-4 && n.z==-8,"0837F930 corner no multiply");
    h=terrain_contact_arithmetic::triangle(0,0.25f,5,7,3,2,n);
    check(h==4 && n.x==-4 && n.z==-8,"0837F8E1 Z edge");
    h=terrain_contact_arithmetic::triangle(0.25f,0,5,7,3,2,n);
    check(h==3.5L && n.x==-4 && n.z==-8,"0837F857 X edge");
    n={0,0,0}; h=3;
    terrain_contact_arithmetic::normalize(n,h);
    check(n.x==0&&n.y==0&&n.z==0&&h==3,"0837F717 zero normal");
    n={0,1,0};
    terrain_contact_arithmetic::normalize(n,h);
    check(n.x==0&&n.y==1&&n.z==0&&h==3,"0837F794 unit normal");
    Vec3 hit{8,9,10}; n={11,12,13};
    check(soldier_ray_arithmetic::entersSphere(&hit,&n,{2,0,0},{-2,0,0},{0,0,0},1)
        && hit.x==1 && hit.y==0 && hit.z==0 && n.x==1,"0837C010 negative-B root");
    check(!soldier_ray_arithmetic::entersSphere(nullptr,nullptr,{2,0,0},{4,0,0},{0,0,0},1),"0837C01C positive-B root");
    check(!soldier_ray_arithmetic::entersSphere(nullptr,nullptr,{2,1,0},{-2,1,0},{0,0,0},1),"0837BFCA tangent refusal");
    check(!soldier_ray_arithmetic::entersSphere(nullptr,nullptr,{0,0,0},{-2,0,0},{0,0,0},1),"0837BF3C inside refusal");
    check(!soldier_ray_arithmetic::entersSphere(nullptr,nullptr,{2,0,0},{1,0,0},{0,0,0},1),"0837C029 end refusal");
    check(!soldier_ray_arithmetic::entersSphere(nullptr,nullptr,{2,0,0},{-2,0,0},{0,0,0},std::nanf("")),"0837C029 unordered refusal");
    check(rotation_sound_arithmetic::target({3,1,2},{0,0,0},{4,4,4})==0.25f,"081EBEE2 axis zero");
    check(rotation_sound_arithmetic::target({1,3,2},{0,0,0},{4,4,4})==0.25f,"081EBED0 axis one");
    check(rotation_sound_arithmetic::target({1,2,3},{0,0,0},{4,4,4})==0.25f,"081EBED0 axis two");
    rotation_axis_arithmetic::Settings settings{2,4,1,10,90,-90,false,false,false,true,false};
    for (int model: {0,1}) {
        float rotation=0,speed=0,excess=0; bool settled=true;
        rotation_axis_arithmetic::step(settings,1,.25f,model,30,rotation,speed,excess,settled);
        check(rotation==.375f && speed==.5f && !settled,"081EA560/081EAA1A driven axis");
    }
    settings.automatic=true; settings.continuous=0;
    float rotation=.01f,speed=0,excess=0; bool settled=true;
    rotation_axis_arithmetic::step(settings,0,.25f,0,30,rotation,speed,excess,settled);
    check(rotation==0 && speed==0,"081EA6A9 synthesized zero crossing");
    rotation=0; speed=0; settings.automatic=false; settings.remember=true; excess=39;
    rotation_axis_arithmetic::step(settings,2,.25f,1,30,rotation,speed,excess,settled);
    check(excess==39 && speed==.5f,"081EA43D excess input cap and payment");
    settings.remember=false; settings.maximumRotation=0; settings.minimumRotation=0;
    rotation=181; speed=0;
    rotation_axis_arithmetic::step(settings,0,.25f,1,30,rotation,speed,excess,settled);
    check(rotation==-179&&!settled,"081EA964 old unbounded wrap");
    settings.minimumRotation=std::nanf(""); rotation=200;
    rotation_axis_arithmetic::step(settings,0,.25f,0,30,rotation,speed,excess,settled);
    check(rotation==200&&!settled,"081EA619 unordered minimum retains bounded path");
    settings={1,1,0,std::nanf(""),90,-90,false,false,true,false,true};
    rotation=0; speed=0; excess=0; settled=true;
    rotation_axis_arithmetic::step(settings,1,1,1,1,rotation,speed,excess,settled);
    check(rotation==1,"081EA8C9 unordered lower cap keeps finite target");
    check(rotation_sound_arithmetic::target({3,1,2},{0,0,0},{std::nanf(""),4,4})==0,
        "081EBF17 unordered range refusal");
    float invalidVelocity=0;
    check(bf2x87::isNaN(smoothing_arithmetic::step(1,1,&invalidVelocity,0,.033333335f))
        &&std::isnan(invalidVelocity),"083B978A invalid smoothing remains unordered");
    const int previousRounding=std::fegetround();
    for (int rounding: {FE_TONEAREST}) {
        std::fesetround(rounding);
        for (int i=0;i<64;++i) {
            const float a=sample(),b=sample(),c=sample();
            check(same(soldier_resolution_arithmetic::accumulatedImpulse({a,a,a},b,c).x,
                impulse(a,b,c)),"083771DB active rounding");
            check(same(bf2x87::store(rotation_axis_arithmetic::integrated(a,b,c,.033333335f)),
                integrated(a,b,c,.033333335f)),"081EAA30 active rounding");
            const Vec3 v{a,b,c},other{c,a,b};
            check(same(soldier_resolution_arithmetic::reachSquared(v,other,.7f,.9f,.033333335f),
                reach(v,other,.7f,.9f,.033333335f)),"083721AA active rounding");
            float expectedVelocity=c,actualVelocity=c;
            const auto expected=smooth(a,b,expectedVelocity,.15f,.033333335f);
            const auto actual=smoothing_arithmetic::step(a,b,&actualVelocity,.15f,.033333335f);
            if (!(actual==expected&&same(actualVelocity,expectedVelocity)))
                std::fprintf(stderr,"mode=%d a=%a b=%a c=%a expected=%La actual=%La velocities=%a/%a\n",rounding,a,b,c,
                    expected,static_cast<long double>(actual),expectedVelocity,actualVelocity);
            check(actual==expected&&same(actualVelocity,expectedVelocity),"083B9710 active rounding");
        }
    }
    std::fesetround(previousRounding);
#else
    std::fprintf(stderr,"instruction oracle requires native dedicated x86\n");
    return 77;
#endif
    std::printf("soldier resolution arithmetic: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
