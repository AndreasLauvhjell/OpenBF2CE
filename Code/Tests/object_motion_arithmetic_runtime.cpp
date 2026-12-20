// [TEMP] [CHOSEN, not recovered] Independent ELF instruction oracles; no engine startup.
#include "../BF2/Game/Objects/Game/LadderUpdateArithmetic.h"
#include "../BF2/Game/Objects/Game/ObjectMotionArithmetic.h"
#include "../BF2/Game/Objects/Game/RopeContainerArithmetic.h"
#include "../BF2/Game/Objects/Game/RopeCollisionArithmetic.h"
#include "../BF2/Game/Objects/Game/WireBoxArithmetic.h"
#include "../BF2/Game/Objects/Game/ZiplineCollisionArithmetic.h"
#include "../BF2/Game/Objects/Game/ZiplinePlacementArithmetic.h"
#include "../BF2/Animation/BoneAnimation/RagDollSimulationArithmetic.h"
#include "../BF2/Animation/BoneAnimation/RagDollSkeletonArithmetic.h"
#include <cstdio>
#include <cstring>
#include <limits>
#include <initializer_list>
#if !defined(_MSC_VER)
namespace {
using dice::hfe::Vec3;
using namespace dice::hfe::world;
int checks,failures;
bool same(float a,float b) { return std::memcmp(&a,&b,4)==0 || (std::isnan(a)&&std::isnan(b)); }
void check(bool ok,const char* name)
{ ++checks; if (!ok) { if (failures<12) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
#if defined(__i386__) || defined(__x86_64__)
// ELF 0818BA17..0818BB18: one axis retains every multiply through its addition.
float climb(float p,float axis,float throttle,float direction,float speed,float dt,float modifier)
{
    float out;
    const float thirty=30;
    __asm__ volatile("flds %2; fmuls %3; fmuls %4; fmuls %5; fmuls %6; fmuls %7; fmuls %8; fadds %1; fstps %0"
        : "=m"(out) : "m"(p),"m"(axis),"m"(throttle),"m"(direction),"m"(speed),"m"(dt),"m"(thirty),"m"(modifier) : "st");
    return out;
}
// ELF 0818BB36..0818BBB4 / 0817C9C0..0817CA10 / 081CFBF0..081CFC40.
float productAdd(float a,float b,float c)
{
    float out;
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0" : "=m"(out) : "m"(a),"m"(b),"m"(c) : "st");
    return out;
}
// ELF 08341E94..08341EF3: X retains its product; Y/Z reload it.
float interpolate(float current,float target,float factor,bool live)
{
    float step,out;
    if (live) __asm__ volatile("flds %3; fsubs %2; fmuls %4; fsts %0; fadds %2; fstps %1"
        : "=m"(step),"=m"(out) : "m"(current),"m"(target),"m"(factor) : "st");
    else __asm__ volatile("flds %3; fsubs %2; fmuls %4; fstps %0; flds %0; fadds %2; fstps %1"
        : "=m"(step),"=m"(out) : "m"(current),"m"(target),"m"(factor) : "st");
    return out;
}
// ELF 08341F93..0834209F: D's store leaves its live value for the average.
float integrate(float current,float old,float acceleration,float dt,float last,float& d,bool live)
{
    const float half=.5f;
    float out,step; long double liveStep;
    __asm__ volatile("flds %2; fsubs %3; flds %4; fmuls %5; fmuls %5; faddp; fsts %0; fadds %6; fmuls %7; fstpt %1"
        : "=m"(d),"=m"(liveStep) : "m"(current),"m"(old),"m"(acceleration),"m"(dt),"m"(last),"m"(half) : "st","st(1)");
    if (live) __asm__ volatile("fldt %1; fadds %2; fstps %0" : "=m"(out) : "m"(liveStep),"m"(current) : "st");
    else __asm__ volatile("fldt %2; fstps %0; flds %0; fadds %3; fstps %1" : "=m"(step),"=m"(out) : "m"(liveStep),"m"(current) : "st");
    return out;
}
// ELF 0834066F..083406AE: live differences, Y/X sum, Z, and unrounded FSQRT.
long double distance(const Vec3& a,const Vec3& b)
{
    long double out;
    __asm__ volatile("flds 4(%1); fsubs 4(%2); fmul %%st,%%st; flds (%1); fsubs (%2); fmul %%st,%%st; faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st,%%st; faddp; fsqrt; fstpt %0"
        : "=m"(out) : "r"(&a),"r"(&b),"m"(*(const float(*)[3])(&a)),"m"(*(const float(*)[3])(&b)) : "st","st(1)");
    return out;
}
// ELF 0817CA99..0817CACF / 081CFCC9..081CFCFF.
float height(float y,int index,float up)
{
    const float quarter=.25f;
    float converted,out;
    __asm__ volatile("cvtsi2ss %1, %%xmm0; movss %%xmm0,%0" : "=m"(converted) : "m"(index) : "xmm0");
    __asm__ volatile("flds %1; fmuls %2; fmuls %3; fadds %4; fstps %0" : "=m"(out) : "m"(converted),"m"(quarter),"m"(up),"m"(y) : "st");
    return out;
}
// ELF 083463FA..0834646E: Y/Z use the last product plus the first pair.
long double worldLane(float a,float b,float c,float x,float y,float z,float translation,bool paired)
{
    long double out;
    if (paired) __asm__ volatile("flds %1; fmuls %4; flds %2; fmuls %5; flds %3; fmuls %6; faddp; faddp; fadds %7; fstpt %0"
        : "=m"(out) : "m"(a),"m"(b),"m"(c),"m"(x),"m"(y),"m"(z),"m"(translation) : "st","st(1)","st(2)");
    else __asm__ volatile("flds %1; fmuls %4; flds %2; fmuls %5; faddp; flds %3; fmuls %6; faddp; fadds %7; fstpt %0"
        : "=m"(out) : "m"(a),"m"(b),"m"(c),"m"(x),"m"(y),"m"(z),"m"(translation) : "st","st(1)");
    return out;
}
// ELF 08179680..081797B8: both directions use the unrounded samples.
void samplePair(float a,float av,float b,float bv,int index,float& from,float& to,float& forward,float& backward)
{
    const float converted=static_cast<float>(index),five=5;
    __asm__ volatile("flds %8; fdivs %9; flds %5; fmul %%st(1),%%st; fadds %4; "
        "flds %7; fmul %%st(2),%%st; fadds %6; fld %%st(1); fsts %0; fsub %%st(1),%%st; fstps %3; "
        "fsts %1; fsub %%st(1),%%st; fstps %2; fstp %%st(0); fstp %%st(0)"
        : "=m"(from),"=m"(to),"=m"(forward),"=m"(backward)
        : "m"(a),"m"(av),"m"(b),"m"(bv),"m"(converted),"m"(five) : "st","st(1)","st(2)","st(3)");
}
#endif
}
int objectMotionArithmeticChecks()
{
#if defined(__i386__) || defined(__x86_64__)
    using namespace dice::anim;
    std::fenv_t environment; std::fegetenv(&environment);
    unsigned random=0x510e527fu;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (int i=0;i<500;++i) {
            float values[9];
            for (float& value : values) { random=random*1664525u+1013904223u; value=static_cast<int>(random%20000001u)-10000000; value*=0.0001f; }
            const float p=values[0],a=values[1],b=values[2],c=values[3],dt=values[4];
            check(same(ladder_update_arithmetic::climb(p,a,b,c,values[5],dt,values[6]),climb(p,a,b,c,values[5],dt,values[6])),"0818BA17 climb chain");
            const float constant=.00050000002f;
            float expected;
            __asm__ volatile("flds %1; fmuls %2; fmuls %3; fadds %4; fstps %0" : "=m"(expected) : "m"(constant),"m"(a),"m"(b),"m"(p) : "st");
            check(same(ladder_update_arithmetic::force(p,a,b),expected),"0818BB36 force order");
            for (bool live : {true,false}) {
                check(same(simulation_arithmetic::interpolate(p,a,b,live),interpolate(p,a,b,live)),"08341E94 interpolation spill");
                float d,oracleD;
                check(same(simulation_arithmetic::integrate(p,a,b,dt,c,d,live),integrate(p,a,b,dt,c,oracleD,live))&&same(d,oracleD),"08341F93 Verlet history and position");
            }
            const Vec3 v{a,b,c},origin{p,dt,values[5]};
            check(skeleton_arithmetic::distance(v,origin)==distance(v,origin),"0834066F distance carrier");
            const Vec3 wire=wire_box_arithmetic::origin(origin,v,values[6]);
            check(same(wire.x,productAdd(a,values[6],p))&&same(wire.y,productAdd(b,values[6],dt)),"0817C9C0/081CFBF0 wire origin");
            check(same(wire_box_arithmetic::height(p,i%5,a),height(p,i%5,a)),"0817CA99/081CFCC9 wire height");
            const auto translated=skeleton_arithmetic::translate(origin,v,bf2x87::wide(values[6]));
            check(same(translated.x,productAdd(a,values[6],p)),"08348305 live distance product");
            const auto point=rope_container_arithmetic::point(origin,v,values[6]);
            float pointX;
            __asm__ volatile("flds %1; fsubs %2; fmuls %3; fadds %2; fstps %0" : "=m"(pointX) : "m"(a),"m"(p),"m"(values[6]) : "st");
            check(same(point.x,pointX),"0817EECC climber point");
            float matrix[16]; for (int k=0;k<16;++k) matrix[k]=values[k%9];
            const auto world=simulation_arithmetic::worldPoint(matrix,v);
            check(world.x==worldLane(matrix[0],matrix[4],matrix[8],a,b,c,matrix[12],false),"08346464 world X association");
            check(world.y==worldLane(matrix[9],matrix[5],matrix[1],c,b,a,matrix[13],true),"08346469 world Y association");
            check(world.z==worldLane(matrix[10],matrix[2],matrix[6],c,a,b,matrix[14],true),"0834646E world Z association");
            Vec3 sa,sb,forward,backward;
            rope_collision_arithmetic::samples(origin,v,v,origin,i%6,sa,sb,forward,backward);
            float oracleA,oracleB,oracleForward,oracleBackward;
            samplePair(p,a,a,p,i%6,oracleA,oracleB,oracleForward,oracleBackward);
            check(same(sa.x,oracleA)&&same(sb.x,oracleB)&&same(forward.x,oracleForward)&&same(backward.x,oracleBackward),"08179680 link sample carriers");
            const auto correction=rope_collision_arithmetic::offset(origin,v);
            check(same(correction.x,productAdd(a,.0001f,p)),"08179A50 link normal offset");
            const float mass=std::fabs(b)+1;
            float fx,fy,step;
            __asm__ volatile("fld1; fdivs %2; fmuls %1; fadds %3; fstps %0" : "=m"(fx) : "m"(a),"m"(mass),"m"(p) : "st");
            __asm__ volatile("fld1; fdivs %3; fmuls %2; fstps %0; flds %0; fadds %4; fstps %1; "
                "flds %5; fadds %1; fstps %1" : "=m"(step),"=m"(fy) : "m"(a),"m"(mass),"m"(p),"m"(c) : "st");
            const auto acceleration=simulation_arithmetic::acceleration({p,p,p},{a,a,a},mass,bf2x87::wide(c));
            check(same(acceleration.x,fx)&&same(acceleration.y,fy),"08342148 inverse mass and force spill");
            const float three=3,eight=8;
            float animation;
            __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0" : "=m"(animation) : "m"(three),"m"(dt),"m"(p) : "st");
            // The stored oracle differs only if its live comparison crosses eight;
            // these broad finite samples have no boundary ambiguity.
            check(same(rope_container_arithmetic::animationStep(p,dt,true),animation>eight ? eight : animation),"0817EC80 animation rate");
        }
    }
    std::fesetenv(&environment);
    Vec3 from,direction;
    zipline_placement_arithmetic::secondRay({0,16777216,0},from,direction);
    check(from.y==16777215&&direction.y==2,"081D2043 second vertical ray stays live");
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(std::isnan(ladder_update_arithmetic::decay(nan)),"0818BD3B unordered force unchanged");
    check(ladder_update_arithmetic::decay(5.5f)==0&&ladder_update_arithmetic::decay(-5.5f)==0,"0818BBD6/0818BD55 force dead band");
    check(simulation_arithmetic::inherited({3,4,0},2).x==1.2f,"083400D6 inherited scale");
    check(!object_motion_arithmetic::stationary({0,0,0},{nan,0,0}),"08176CD0 unordered movement resets timer");
    check(skeleton_arithmetic::legNormal({1,0,0},{0,0,1},{0,0,0}).y==1,"08348080 leg normal orientation");
    check(skeleton_arithmetic::armNormal({1,0,0},{0,0,1},{0,0,0}).y==1,"08347BAD arm normal orientation");
    Vec3 fallbackFrom,fallbackDirection;
    zipline_collision_arithmetic::fallback({1,2,3},{1,0,0},{0,-1,0},fallbackFrom,fallbackDirection);
    check(fallbackFrom.x==.9f&&fallbackDirection.x==-.1f&&fallbackDirection.y==-1,"081D4110 live fallback direction");
    Vec3 motion{0,0,0}; zipline_collision_arithmetic::advance(motion,{0,-1,0},.5f);
    check(motion.y==-.49000001f,"081D47A3 live zipline slope step");
    check(rope_container_arithmetic::raised(1,.5f,.5f)==1.5f,"0817F029 doubled link height");
    const int defaultFailures=failures;
    std::fegetenv(&environment); std::fesetround(FE_DOWNWARD);
    volatile float input[]={0.999999940395355224609375f,
        0.0004734859685413539409637451171875f,
        0.0001192879353766329586505889892578125f};
    const Vec3 nearUnit{input[0],input[1],input[2]};
    const float one=1,epsilon=std::numeric_limits<float>::epsilon();
    float unitDifference,reversedDifference;
    // ELF 081798E6..08179910: live squares, pair then Z, squaredLength-1,
    // binary32 store. The reversed subtraction would round to -epsilon.
    __asm__ volatile("flds 4(%2); fmul %%st,%%st; flds (%2); fmul %%st,%%st; faddp; "
        "flds 8(%2); fmul %%st,%%st; faddp; fld %%st; fsubs %3; fstps %0; fsubrs %3; fstps %1"
        : "=m"(unitDifference),"=m"(reversedDifference) : "r"(&nearUnit),"m"(one),"m"(*(const float(*)[3])(&nearUnit)) : "st","st(1)");
    const Vec3 normal=rope_collision_arithmetic::normalSum(nearUnit,{0,0,0});
    std::fesetenv(&environment);
    check(unitDifference<epsilon&&std::fabs(reversedDifference)==epsilon&&
          normal.x==nearUnit.x&&normal.y==nearUnit.y&&normal.z==nearUnit.z,
          "0817990E downward near-unit subtraction direction");
    std::printf("object motion downward diagnostic: %d failures\n",failures-defaultFailures);
    failures=defaultFailures;
#else
    check(false,"x87 instruction cases require x86");
#endif
    std::printf("object motion arithmetic: %d checks, %d failures\n",checks,failures);
    return failures;
}
#endif
