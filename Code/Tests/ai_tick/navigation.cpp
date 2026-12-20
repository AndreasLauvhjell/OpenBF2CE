// [TEMP] [CHOSEN, not recovered] Navigation expressions against ELF instruction sequences.
#include "../../BF2/AI/AIDLL/AI/AIUtils/NavigationTickArithmetic.h"
#include "../ai_numeric_equal.h"
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#if defined(__x86_64__) || defined(__i386__)
using namespace dice::hfe;
namespace n=dice::hfe::ai::navigation_tick_arithmetic;
namespace a=dice::hfe::ai::navigation_arithmetic;
static unsigned checks;
template<class T> static void equal(const char* site,T actual,T expected)
{
    ++checks;
    if (ai_fixture::sameNumber(actual,expected)) return;
    std::fprintf(stderr,"navigation instruction mismatch at %s\n",site);std::abort();
}
static long double squareInstructions(const Vec3& position,const Vec3& point)
{
    // ELF 001941F3..0019422D: (dy*dy + dx*dx) + dz*dz; scratch stores do not pop.
    long double result;
    __asm__ volatile("flds 4(%1); fsubs 4(%2); fmul %%st(0); "
        "flds 0(%1); fsubs 0(%2); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; fstpt %0"
        :"=m"(result):"r"(&position),"r"(&point):"memory","st","st(1)");
    return result;
}
static float obstacleInstructions(const Vec3& position,const Vec3& point)
{
    // ELF 00194DCA..00194DF6: point minus position; z*z + (y*y + x*x).
    float result;
    __asm__ volatile("flds 4(%2); fsubs 4(%1); fmul %%st(0); "
        "flds 0(%2); fsubs 0(%1); fmul %%st(0); faddp; "
        "flds 8(%2); fsubs 8(%1); fmul %%st(0); fxch; faddp; fstps %0"
        :"=m"(result):"r"(&position),"r"(&point):"memory","st","st(1)");
    return result;
}
static float rootStoreInstructions(long double square,float previous)
{
    // ELF 001943EB..00194447: FSQRT, add the previous float, then store once.
    float result;
    __asm__ volatile("fldt %1; fsqrt; fadds %2; fstps %0"
        :"=m"(result):"m"(square),"m"(previous):"st");
    return result;
}
static bool cachedInstructions(double now,double previous)
{
    // ELF 0019415F..00194171: the cached arm needs an ordered 0.5 > difference.
    volatile float half=.5f;unsigned char result;
    __asm__ volatile("fldl %1; fsubl %2; flds %3; fucomip %%st(1); fstp %%st(0); seta %0"
        :"=qm"(result):"m"(now),"m"(previous),"m"(half):"cc","st","st(1)");
    return result!=0;
}
static bool traceInstructions(const Vec3& position,const Vec3& previous)
{
    volatile float epsilon=1.1920928955078125e-7f;
    for (unsigned lane=0;lane<3;++lane) {
        const float x=lane==0?position.x:lane==1?position.y:position.z;
        const float y=lane==0?previous.x:lane==1?previous.y:previous.z;
        unsigned char within;float spill;
        // ELF 00195092..001950E3: only Z rounds before the absolute-value comparison.
        if (lane==2) {
            __asm__ volatile("flds %1; fsubs %2; fstps %0"
                :"=m"(spill):"m"(x),"m"(y):"st");
            __asm__ volatile("flds %1; fabs; flds %2; fucomip %%st(1); fstp %%st(0); setae %0"
                :"=qm"(within):"m"(spill),"m"(epsilon):"cc","st","st(1)");
        } else {
            __asm__ volatile("flds %1; fsubs %2; fabs; flds %3; fucomip %%st(1); fstp %%st(0); setae %0"
                :"=qm"(within):"m"(x),"m"(y),"m"(epsilon):"cc","st","st(1)");
        }
        if (!within) return true;
    }
    return false;
}
static Vec2 normalInstructions(Vec2 direction)
{
    long double sum;float stored;
    __asm__ volatile("flds %2; fmul %%st(0); flds %3; fmul %%st(0); faddp; fsts %1; fstpt %0"
        :"=m"(sum),"=m"(stored):"m"(direction.y),"m"(direction.x):"st","st(1)");
    volatile float epsilon=1.1920928955078125e-7f,tiny=1.4210854715202004e-14f,one=1;
    if (epsilon>std::fabs(sum-one)) return direction;
    if (tiny>std::fabs(stored)) return {0,0};
    // ELF 001945A0..001945C7: no float reciprocal store before either product.
    __asm__ volatile("fldt %1; fsqrt; fdivrs %2; flds 0(%0); fmul %%st(1); fstps 0(%0); "
        "fmuls 4(%0); fstps 4(%0)"
        : :"r"(&direction),"m"(sum),"m"(one):"memory","st","st(1)");
    return direction;
}
#include "path_container_cases.h"
int main()
{
    const int rounding=std::fegetround();std::fesetround(FE_TONEAREST);
    pathContainerCases<std::int32_t>();
    pathContainerCases<std::uint16_t>();
    volatile float corpus[]={.13f,-.37f,.91f,1.1920928955078125e-7f,-1e-20f,0,1,
        std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()};
    unsigned squareDifferent=0,rootDifferent=0,normalDifferent=0;
    for (unsigned i=0;i<729;++i) {
        const Vec3 point={corpus[i%9],corpus[(i/9)%9],corpus[(i/81)%9]};
        const Vec3 previous={corpus[(i+1)%9],corpus[(i+2)%9],corpus[(i+3)%9]};
        const long double square=squareInstructions(point,previous);
        equal("00194DF6",n::obstacleSquare(point,previous),obstacleInstructions(point,previous));
        equal("00194255",bf2x87::store(a::distance(point,previous)),rootStoreInstructions(square,corpus[5]));
        equal("00194447",bf2x87::store(a::distance(point,previous)+bf2x87::wide(corpus[0])),
            rootStoreInstructions(square,corpus[0]));
        equal("0019509A..001950E3",n::traceMoved(point,previous),traceInstructions(point,previous));
        Vec2 direction={point.x,point.z};const Vec2 expected=normalInstructions(direction);
        n::normalHeading(direction);equal("001945C5",direction.x,expected.x);equal("001945C7",direction.y,expected.y);
        // Width discriminators against the former binary32 intermediate expressions.
        volatile float dx=point.x-previous.x,dy=point.y-previous.y,dz=point.z-previous.z;
        volatile float xx=dx*dx,yy=dy*dy,zz=dz*dz,xy=xx+yy,narrowSquare=xy+zz;
        const float expectedSquare=obstacleInstructions(point,previous);
        if (std::isfinite(expectedSquare)&&narrowSquare!=expectedSquare) ++squareDifferent;
        const float expectedRoot=rootStoreInstructions(square,corpus[5]);
        if (std::isfinite(expectedRoot)&&std::sqrt(narrowSquare)!=expectedRoot) ++rootDifferent;
        volatile float nx=point.x*point.x,nz=point.z*point.z,length=nx+nz;
        if (std::isfinite(expected.x)&&std::isfinite(expected.y)
            &&std::fabs(length-1.f)>=1.1920928955078125e-7f&&std::fabs(length)>=1.4210854715202004e-14f) {
            volatile float inverse=1.f/std::sqrt(length),x=point.x*inverse,z=point.z*inverse;
            if (x!=expected.x||z!=expected.y) ++normalDifferent;
        }
    }
    volatile double times[]={.1,.6,.1+0x1p-54,std::numeric_limits<double>::quiet_NaN()};
    for (double now:times) for (double previous:times)
        equal("00194171",n::cachedHeading(now,previous),cachedInstructions(now,previous));
    const Vec3 previous={corpus[5],corpus[5],corpus[5]};
    const Vec3 x={corpus[3],corpus[5],corpus[5]},z={corpus[5],corpus[5],corpus[3]};
    const Vec3 shifted={corpus[4],corpus[5],corpus[4]};
    equal("0019509E live X threshold",n::traceMoved(x,shifted),true);
    equal("001950E3 stored Z threshold",n::traceMoved(z,{previous.x,previous.y,shifted.z}),false);
    equal("00194DF6 corpus distinguishes float arithmetic",squareDifferent>0,true);
    equal("00194255 corpus distinguishes float root arguments",rootDifferent>0,true);
    equal("001945C7 corpus distinguishes float reciprocal",normalDifferent>0,true);
    // ELF 00194553 -> 0036C4F3: ACOSF receives a float zero for this heading.
    // The chosen library policy gives binary80 pi/2, while FLD at 0036C4F8
    // reads binary32 pi/2 (word 3FC90FDB). FSTP at 00194566 rounds their
    // live difference once; 00194664 caches that float. These constants come
    // from their actual encodings, independently of the production helper.
    volatile float halfPi=0x1.921fb6p+0f,zero=0;
    const auto angle=bf2x87::libAcosf(zero);
    equal("0036C4F3 policy acosf(0)",static_cast<long double>(angle),0x1.921fb54442d1846ap+0L);
    equal("00194566 rounded half-pi residual",bf2x87::store(bf2x87::wide(halfPi)-angle),0x1.777a5cp-25f);
    std::fesetround(rounding);
    std::printf("AI navigation tick arithmetic: %u checks passed\n",checks);
}
#else
int main()
{
    std::puts("AI navigation tick arithmetic requires an x87 instruction oracle");
    return 77;
}
#endif
