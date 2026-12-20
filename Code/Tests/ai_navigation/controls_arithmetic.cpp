// [TEMP] [CHOSEN, not recovered] Numeric replay of AI ELF instructions without engine services.
#include "../../BF2/AI/AIDLL/AI/AIUtils/NavigationArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/PlanArithmetic.h"
#include <cfenv>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <sys/wait.h>
#include <unistd.h>
using dice::hfe::Vec2;
using dice::hfe::Vec3;
namespace n = dice::hfe::ai::navigation_arithmetic;
namespace p = dice::hfe::ai::plan_arithmetic;
static unsigned checks;
static void equal(const char* address,long double actual,long double expected)
{
    ++checks;
    if (actual==expected && (actual!=0 || std::signbit(actual)==std::signbit(expected))) return;
    if (std::isnan(actual) && std::isnan(expected)) return;
    std::fprintf(stderr,"AI control arithmetic assertion %u at ELF %s: actual %La, expected %La\n",
                 checks,address,actual,expected);
    std::fflush(stderr); std::abort();
}
#if defined(__x86_64__)
// ELF 002BA02F..002BA086 and 002BA1D1..002BA212: independent live/spilled tests.
static Vec3 lookOracle(Vec3 direction)
{
    const float epsilon=1.1920929e-07f,one=1; long double sum,root; float copy;
    unsigned char nearUnit,nearZero;
    __asm__ volatile("flds 4(%4); fmul %%st(0); flds 0(%4); fmul %%st(0); faddp; "
        "flds 8(%4); fmul %%st(0); faddp; fstpt %0; fldt %0; fsubs %5; fabs; "
        "flds %6; fucomip %%st(1); fstp %%st(0); seta %1; "
        "fldt %0; fstps %2; flds %2; fabs; flds %6; fucomip %%st(1); fstp %%st(0); seta %3"
        : "=m"(sum),"=qm"(nearUnit),"=m"(copy),"=qm"(nearZero)
        : "r"(&direction),"m"(one),"m"(epsilon) : "cc","memory","st","st(1)");
    if (nearUnit) return direction;
    if (nearZero) return {0,0,0};
    __asm__ volatile("fldt %1; fsqrt; fstpt %0" : "=m"(root) : "m"(sum) : "st");
    if (std::isnan(root)) root=::sqrtf(static_cast<float>(sum));
    __asm__ volatile("fldt %0; fdivrs %1; flds 0(%2); fmul %%st(1); fstps 0(%2); "
        "flds 4(%2); fmul %%st(1); fstps 4(%2); fmuls 8(%2); fstps 8(%2)"
        : : "m"(root),"m"(one),"r"(&direction) : "memory","st","st(1)");
    return direction;
}
// ELF 00194736..00194772 and 002CE415..002CE452: Y-square + X-square, then Z-square.
static long double distanceOracle(const Vec3& a,const Vec3& b)
{
    long double sum,root;
    __asm__ volatile("flds 0(%2); fsubs 0(%3); fmul %%st(0); "
        "flds 4(%2); fsubs 4(%3); fmul %%st(0); faddp; "
        "flds 8(%2); fsubs 8(%3); fmul %%st(0); faddp; "
        "fstpt %0; fldt %0; fsqrt; fstpt %1"
        : "=m"(sum),"=m"(root) : "r"(&a),"r"(&b) : "memory","st","st(1)");
    return std::isnan(root) ? ::sqrtf(static_cast<float>(sum)) : root;
}
// ELF 002AAFDC..002AB015: the car root spills to binary32.
static float speedOracle(float x,float z)
{
    float result; long double sum;
    __asm__ volatile("flds %2; fmul %%st(0); flds %3; fmul %%st(0); faddp; "
        "fstpt %1; fldt %1; fsqrt; fstps %0"
        : "=m"(result),"=m"(sum) : "m"(x),"m"(z) : "st","st(1)");
    return std::isnan(result) ? ::sqrtf(static_cast<float>(sum)) : result;
}
// ELF 00192976..001929B9 / 00192A2F..00192A80: preserve both scale operations.
static float probeOracle(float origin,float axis,bool opposite)
{
    const float two=2; float result;
    if (opposite)
        __asm__ volatile("flds %2; fmuls %3; fmuls %3; fsubrs %1; fstps %0"
            : "=m"(result) : "m"(origin),"m"(axis),"m"(two) : "st");
    else
        __asm__ volatile("flds %2; fmuls %3; fadds %1; fstps %0"
            : "=m"(result) : "m"(origin),"m"(axis),"m"(two) : "st");
    return result;
}
// ELF 002B23B9..002B2439 / 002B3558..002B35E0: live differences, stored direction.
static float directionOracle(const Vec2& point,const Vec2& position,Vec2& direction,
                             bool narrow=false,float epsilon=1e-05f)
{
    long double sum,length; const float one=1; float result;
    __asm__ volatile("flds 0(%3); fsubs 0(%4); fsts 0(%5); fmul %%st(0); "
        "flds 4(%3); fsubs 4(%4); fsts 4(%5); fmul %%st(0); faddp; "
        "fstpt %0; fldt %0; fsqrt; fstpt %1"
        : "=m"(sum),"=m"(length) : "m"(epsilon),"r"(&point),"r"(&position),"r"(&direction)
        : "memory","st","st(1)");
    if (std::isnan(length)) length=::sqrtf(static_cast<float>(sum));
    if (narrow) length=static_cast<float>(length);
    unsigned char normalize;
    __asm__ volatile("flds %2; fldt %1; fucomip %%st(1); fstp %%st(0); seta %0"
        : "=qm"(normalize) : "m"(length),"m"(epsilon) : "cc","st","st(1)");
    if (normalize)
        __asm__ volatile("fldt %0; fdivrs %1; flds 0(%2); fmul %%st(1); fstps 0(%2); "
            "fmuls 4(%2); fstps 4(%2)"
            : : "m"(length),"m"(one),"r"(&direction) : "memory","st","st(1)");
    __asm__ volatile("fldt %1; fstps %0" : "=m"(result) : "m"(length) : "st");
    return result;
}

// ELF 002B4266..002B42A4 and 002C456D..002C45AB.
static float turnOracle(float angle,float start,float scale,float reduction)
{
    const float zero=0,one=1; float result;
    __asm__ volatile("flds %1; fabs; fsubs %2; flds %5; fucomi %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fmuls %3; flds %6; fxch %%st(1); "
        "fucomi %%st(1); fcmovnbe %%st(1),%%st; fmuls %4; fsubrp; fstps %0"
        : "=m"(result) : "m"(angle),"m"(start),"m"(scale),"m"(reduction),"m"(zero),"m"(one)
        : "cc","st","st(1)");
    return result;
}

// ELF 002B40D2..002B4112: clamp and square before the ordered 225 comparison.
static float approachOracle(float distance,float radius)
{
    const float zero=0,half=.5f,limit=225,low=.2f; long double squared; float result;
    __asm__ volatile("flds %1; fsubs %2; fsubs %3; fldz; fxch %%st(1); fucomi %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fmul %%st(0); fstpt %0"
        : "=m"(squared) : "m"(distance),"m"(radius),"m"(half) : "cc","st","st(1)");
    if (!(limit>squared)) return 1;
    __asm__ volatile("fldt %1; fdivs %2; flds %3; fxch %%st(1); fucomi %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fstps %0"
        : "=m"(result) : "m"(squared),"m"(limit),"m"(low) : "cc","st","st(1)");
    (void)zero;
    return result;
}

// ELF 002C440E..002C4466: no approach-factor spill before the turn selection/product.
static float tankOracle(float squared,float radius,float fallOff,float turn,float maximum)
{
    const float half=.5f,low=.35f; long double gap,approach=1; float result;
    __asm__ volatile("flds %1; fsubs %2; fsubs %3; fstpt %0"
        : "=m"(gap) : "m"(squared),"m"(radius),"m"(half) : "st");
    if (fallOff>gap)
        __asm__ volatile("fldt %1; fdivs %2; flds %3; fxch %%st(1); fucomi %%st(1); "
            "fcmovbe %%st(1),%%st; fstp %%st(1); fstpt %0"
            : "=m"(approach) : "m"(gap),"m"(fallOff),"m"(low) : "cc","st","st(1)");
    __asm__ volatile("fldt %1; flds %2; fucomi %%st(1); fcmovnbe %%st(1),%%st; "
        "fstp %%st(1); fmuls %3; fstps %0"
        : "=m"(result) : "m"(approach),"m"(turn),"m"(maximum) : "cc","st","st(1)");
    return result;
}

// ELF 002D0C19..002D0D1F: signed-square response, two clamps, low-speed sign.
static float throttleOracle(float target,float length,float reference)
{
    const float one=1,three=3,fifteen=15,negative=-1; long double response,result;
    __asm__ volatile("flds %2; fmuls %3; fsubrs %1; fdivs %4; flds %5; fxch %%st(1); "
        "fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); fstpt %0"
        : "=m"(response) : "m"(target),"m"(length),"m"(reference),"m"(three),"m"(one)
        : "cc","st","st(1)");
    const float sign=response>0 ? 1 : 0>response ? -1 : 0;
    __asm__ volatile("fldt %1; fmul %%st(0); fmuls %2; flds %3; fdivs %4; faddp; "
        "flds %5; fucomi %%st(1); ja 1f; fstp %%st(0); flds %6; fxch %%st(1); "
        "fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); jmp 2f; "
        "1: fstp %%st(1); 2: fstpt %0"
        : "=m"(result) : "m"(response),"m"(sign),"m"(target),"m"(fifteen),"m"(negative),"m"(one)
        : "cc","st","st(1)");
    if (result!=0 && 1.5f>std::fabs(length)) result=result>0 ? 1 : 0>result ? -1 : 0;
    return static_cast<float>(result);
}
// ELF 00193A85..00193B5C: same compare-and-pop decisions, with exact extended spills.
static long double parameterOracle(const Vec2& a,const Vec2& b,float t,float radius)
{
    const Vec3 av={a.x,0,a.y},bv={b.x,0,b.y};
    const long double length=distanceOracle(bv,av);
    const float halfScale=.5f,marginScale=.8f,one=1;
    long double half,along,margin,result;
    __asm__ volatile("fldt %4; fmuls %5; fstpt %0; fldt %4; fmuls %6; fstpt %1; "
        "flds %7; fmuls %8; flds %9; fxch %%st(1); fucomi %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fldt %0; fucomi %%st(1); fxch %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fstpt %2; flds %6; fstpt %3"
        : "=m"(half),"=m"(along),"=m"(margin),"=m"(result)
        : "m"(length),"m"(halfScale),"m"(t),"m"(radius),"m"(marginScale),"m"(one)
        : "cc","st","st(1)");
    unsigned char first,adjust;
    __asm__ volatile("fldt %2; fldt %1; fucomip %%st(1); fstp %%st(0); setbe %0"
        : "=qm"(first) : "m"(half),"m"(along) : "cc","st","st(1)");
    if (first) {
        __asm__ volatile("fldt %2; fldt %3; fsubrp; fldt %1; fucomip %%st(1); fstp %%st(0); seta %0"
            : "=qm"(adjust) : "m"(along),"m"(length),"m"(margin) : "cc","st","st(1)");
        if (adjust)
            __asm__ volatile("fldt %1; fldt %2; fdivrp; fsubrs %3; fstpt %0"
                : "=m"(result) : "m"(margin),"m"(length),"m"(one) : "st","st(1)");
    } else {
        __asm__ volatile("fldt %2; fldt %1; fucomip %%st(1); fstp %%st(0); seta %0"
            : "=qm"(adjust) : "m"(margin),"m"(along) : "cc","st","st(1)");
        if (adjust)
            __asm__ volatile("fldt %1; fldt %2; fdivrp; fstpt %0"
                : "=m"(result) : "m"(margin),"m"(length) : "st","st(1)");
    }
    __asm__ volatile("fldt %0; flds %1; fxch %%st(1); fucomi %%st(1); "
        "fcmovnbe %%st(1),%%st; fstp %%st(1); fstpt %0"
        : "+m"(result) : "m"(one) : "cc","st","st(1)");
    return result;
}
static void run(unsigned block)
{
    unsigned state=0x37ab1u;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        if (block==6) {
            const float edge=0.000345266983f;
            const Vec3 cases[]={{1,0,0},{std::nextafter(1.0f,0.0f),0,0},
                {std::nextafter(1.0f,2.0f),0,0},{1,edge,0},{1,0,edge},
                {edge,0,0},{std::nextafter(edge,0.0f),0,0},{std::nextafter(edge,1.0f),0,0},
                {0,0,0},{-0.0f,0,-0.0f},{1,std::numeric_limits<float>::quiet_NaN(),2},
                {std::numeric_limits<float>::infinity(),1,2}};
            for (const Vec3& input : cases) {
                Vec3 actual=input; p::lookDirection(actual); const Vec3 expected=lookOracle(input);
                equal("002BA1EF",actual.x,expected.x);
                equal("002BA1FD",actual.y,expected.y);
                equal("002BA200",actual.z,expected.z);
            }
        }
        for (unsigned sample=0;sample<12000;++sample) {
            float a[8];
            for (float& v : a) {
                state=state*1664525u+1013904223u;
                const unsigned bits=(state&0x807fffffu)|((state%250u+2u)<<23);
                std::memcpy(&v,&bits,4);
            }
            if (sample%31==0) a[1]=std::numeric_limits<float>::quiet_NaN();
            if (sample%37==0) a[2]=std::numeric_limits<float>::infinity();
            const Vec3 v={a[0],a[1],a[2]},w={a[3],a[4],a[5]};
            if (block==0) {
                equal("002AAFF0",p::carSpeed(a[0],a[1]),speedOracle(a[0],a[1]));
                equal("002CE435",p::planeSpeed(v),static_cast<float>(distanceOracle(v,{0,0,0})));
            } else if (block==1) {
                equal("00194772",static_cast<long double>(n::distance(v,w)),distanceOracle(v,w));
                equal("001929AE",n::probe(a[0],a[1]),probeOracle(a[0],a[1],false));
                equal("00192A7A",n::oppositeProbe(a[0],a[1]),probeOracle(a[0],a[1],true));
            } else if (block==2) {
                const Vec2 point={a[0],a[1]},position={a[2],a[3]}; Vec2 actual,expected;
                equal("002B2439",p::boatDirection(point,position,actual),directionOracle(point,position,expected));
                equal("002B2427",actual.x,expected.x); equal("002B242A",actual.y,expected.y);
            } else if (block==3) {
                const Vec2 a2={a[0],a[1]},b2={a[2],a[3]};
                equal("00193B5C",static_cast<long double>(n::portalParameter(a2,b2,a[4],a[5])),
                      parameterOracle(a2,b2,a[4],a[5]));
                Vec3 actual;
                const long double t=a[6]; n::portalPoint(v,w,bf2x87::wide(a[6]),actual);
                for (int i=0;i<3;++i) {
                    const float x=(&v.x)[i],y=(&w.x)[i]; float expected;
                    __asm__ volatile("flds %2; fsubs %1; fldt %3; fmulp; fadds %1; fstps %0"
                        : "=m"(expected) : "m"(x),"m"(y),"m"(t) : "st","st(1)");
                    equal("00193E4E",(&actual.x)[i],expected);
                }
            } else if (block==4) {
                const Vec2 point={a[0],a[1]},position={a[2],a[3]}; Vec2 actual,expected;
                const float epsilon=sample&1 ? 1e-05f : 1e-06f;
                equal("002B3EF3",p::vehicleDirection(point,position,actual,epsilon),
                      directionOracle(point,position,expected,true,epsilon));
                equal("002B3F4F",actual.x,expected.x); equal("002B3F55",actual.y,expected.y);
                equal("002B42A4",p::turnFactor(a[0],.2f,1.8f,.8f),turnOracle(a[0],.2f,1.8f,.8f));
                equal("002C45AB",p::turnFactor(a[0],.35f,2.5f,.7f),turnOracle(a[0],.35f,2.5f,.7f));
                equal("002B4112",p::carApproach(a[0],a[1]),approachOracle(a[0],a[1]));
                equal("002C4466",p::tankSpeed(a[0],a[1],196,a[2],a[3]),tankOracle(a[0],a[1],196,a[2],a[3]));
                float forward;
                __asm__ volatile("flds 4(%1); fmuls 4(%2); flds 0(%1); fmuls 0(%2); faddp; "
                    "flds 8(%1); fmuls 8(%2); faddp; fstps %0"
                    : "=m"(forward) : "r"(&v),"r"(&w) : "memory","st","st(1)");
                equal("002B3E58",p::forwardSpeed(v,w),forward);
            } else if (block==5) {
                equal("002D0D1F",p::tankThrottle(a[0],a[1],a[2]),throttleOracle(a[0],a[1],a[2]));
                const float one=1,modifier=.3f,offset=.6f,scale=2,small=.05f; float limit,rotation;
                __asm__ volatile("flds %1; fmul %%st(0); fmuls %2; flds %3; fxch %%st(1); "
                    "fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); fstps %0"
                    : "=m"(limit) : "m"(a[0]),"m"(modifier),"m"(one) : "cc","st","st(1)");
                equal("002D0F31",p::tankVelocityLimit(a[0],modifier),limit);
                __asm__ volatile("flds %1; fabs; fadds %2; fdivs %3; flds %4; fxch %%st(1); "
                    "fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); fmuls %5; fmuls %6; fstps %0"
                    : "=m"(rotation) : "m"(a[0]),"m"(small),"m"(offset),"m"(one),"m"(a[1]),"m"(scale)
                    : "cc","st","st(1)");
                equal("002D0F8F",p::tankRotation(a[0],a[1],offset,scale),rotation);
                long double product;
                __asm__ volatile("flds %1; fmuls %2; fstpt %0"
                    : "=m"(product) : "m"(a[0]),"m"(a[1]) : "st");
                const float stored=static_cast<float>(product);
                const float sign=stored>0 ? 1 : 0>stored ? -1 : 0;
                const float target=std::fabs(product)>a[2] ? sign*a[2] : stored;
                equal("002D0C19",p::tankTargetSpeed(a[0],a[1],a[2]),target);
                float actualSign;
                const float actual=p::tankAngle(a[0],a[1],1,2,actualSign),two=2; long double ratio,angle;
                __asm__ volatile("flds %1; fabs; fdivs %2; flds %3; fxch %%st(1); "
                    "fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); fstpt %0"
                    : "=m"(ratio) : "m"(a[0]),"m"(two),"m"(one) : "cc","st","st(1)");
                const float selected=1>std::fabs(a[0]) ? 0 : a[1];
                __asm__ volatile("fldt %1; fmul %%st(0); fmuls %2; fstpt %0"
                    : "=m"(angle) : "m"(ratio),"m"(selected) : "st");
                equal("002D092D",actual,static_cast<float>(angle));
                equal("002D0949",actualSign,angle>0 ? 1 : 0>angle ? -1 : 0);
            } else {
                Vec3 actual=v; p::lookDirection(actual);
                const Vec3 expected=lookOracle(v);
                equal("002BA1EF",actual.x,expected.x);
                equal("002BA1FD",actual.y,expected.y);
                equal("002BA200",actual.z,expected.z);
            }
        }
    }
    std::printf("AI control arithmetic block %u: %u checks passed\n",block,checks); std::fflush(stdout);
}
#endif
int main()
{
#if !defined(__x86_64__)
    std::fputs("AI control arithmetic requires x86_64 instruction oracles\n",stderr); return 77;
#else
    unsigned failed=0;
    for (unsigned block=0;block<7;++block) {
        const pid_t child=fork();
        if (child<0) { std::perror("AI control arithmetic fork"); ++failed; continue; }
        if (!child) { run(block); std::_Exit(0); }
        int status=0; pid_t waited;
        do { waited=waitpid(child,&status,0); } while (waited<0 && errno==EINTR);
        if (waited!=child || !WIFEXITED(status) || WEXITSTATUS(status)) {
            std::fprintf(stderr,"AI control arithmetic block %u failed (status 0x%x)\n",block,status); ++failed;
        }
    }
    if (failed) return 1;
    std::puts("AI control arithmetic: all independent blocks passed");
#endif
}
