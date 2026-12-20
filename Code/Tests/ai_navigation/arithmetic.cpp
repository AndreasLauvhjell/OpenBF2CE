// [TEMP] [CHOSEN, not recovered] Original ELF instruction sequences, independent of the helpers.
#include "../../BF2/AI/AIDLL/AI/AIUtils/NavigationArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/PlanArithmetic.h"
#include <cfenv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <sys/wait.h>
#include <unistd.h>
namespace n = dice::hfe::ai::navigation_arithmetic;
namespace p = dice::hfe::ai::plan_arithmetic;
using dice::hfe::Vec3;
static unsigned checks;
static void require(bool value) { ++checks; if (!value) { std::fprintf(stderr,"AI navigation arithmetic assertion %u\n",checks); std::abort(); } }
static void equal(float a, float b) { require(std::memcmp(&a,&b,4)==0 || (std::isnan(a)&&std::isnan(b))); }
#if defined(__x86_64__)
// ELF 001CDA00..001CDA13; caller 002B9AC3..002B9B52 stores the mean as binary32.
static float averageOracle(const float* a)
{
    const float scale=.1f; float result;
    __asm__ volatile("fldz; fadds 0(%1); fadds 4(%1); fadds 8(%1); fadds 12(%1); "
        "fadds 16(%1); fadds 20(%1); fadds 24(%1); fadds 28(%1); fadds 32(%1); fadds 36(%1); "
        "fmuls %2; fstps %0" : "=m"(result) : "r"(a),"m"(scale) : "memory","st");
    return result;
}
// ELF 00194AB4..00194B4F: unordered max selections and the live last-point subtraction.
static long double limitOracle(bool soldier, float distance, bool last, float radius)
{
    const float one=1,small=.5f; long double result;
    if (soldier) return small;
    __asm__ volatile("flds %2; flds %1; fucomi %%st(1); fcmovbe %%st(1),%%st; "
        "fstp %%st(1); fstpt %0" : "=m"(result) : "m"(distance),"m"(one) : "cc","st","st(1)");
    if (last) __asm__ volatile("fldt %0; flds %2; fsubrs %1; fucomi %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fstpt %0"
        : "+m"(result) : "m"(radius),"m"(one) : "cc","st","st(1)");
    return result;
}
// ELF 00194A7D..00194A99 and 00194ADA..00194B15.
static bool arrivedOracle(const float* a, bool soldier, float distance, bool last, float radius)
{
    float height;
    __asm__ volatile("flds 4(%1); fsubs 16(%1); fstps %0" : "=m"(height) : "r"(a) : "memory","st");
    if (std::fabs(height)>3) return false;
    const long double limit=limitOracle(soldier,distance,last,radius); unsigned char result;
    __asm__ volatile("fldt %2; fmul %%st(0); flds 0(%1); fsubs 12(%1); fmul %%st(0); "
        "fldz; fmul %%st(0); faddp; flds 8(%1); fsubs 20(%1); fmul %%st(0); faddp; "
        "fxch %%st(1); fucomip %%st(1); fstp %%st(0); seta %0"
        : "=qm"(result) : "r"(a),"m"(limit) : "cc","memory","st","st(1)","st(2)");
    return result;
}
// ELF 00191E20..00191E90 / 00191F77..00191FED: Y-square + X-square, then Z-square.
static long double distanceOracle(const float* a, const Vec3& b)
{
    long double result;
    __asm__ volatile("flds 0(%1); fsubs 0(%2); fmul %%st(0); "
        "flds 4(%1); fsubs 4(%2); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; fstpt %0"
        : "=m"(result) : "r"(a),"r"(&b) : "memory","st","st(1)");
    return result;
}
// ELF 002BA345..002BA367, and the three identical rotate2d copies. Re-read input after X.
static void rotateOracle(const Vec3& input, Vec3& output, float cosine, long double sine)
{
    __asm__ volatile("fldt %3; flds %2; flds 0(%0); flds 8(%0); fxch %%st(1); "
        "fmul %%st(2); fxch %%st(1); fmul %%st(3); fsubrp; fstps 0(%1); "
        "fxch %%st(1); fmuls 0(%0); fxch %%st(1); fmuls 8(%0); faddp; fstps 8(%1)"
        : : "r"(&input),"r"(&output),"m"(cosine),"m"(sine) : "memory","st","st(1)","st(2)","st(3)");
}
// ELF 002AB2F5..002AB30B and 002AB425..002AB43B.
static long double clampOracle(long double value)
{
    const float low=-1,high=1; long double result;
    __asm__ volatile("fldt %1; flds %2; fucomip %%st(1); ja 1f; "
        "flds %3; fxch %%st(1); fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); jmp 2f; "
        "1: fstp %%st(0); flds %2; 2: fstpt %0"
        : "=m"(result) : "m"(value),"m"(low),"m"(high) : "cc","st","st(1)");
    return result;
}
// ELF 002AB366..002AB39D.
static float slopeOracle(float speed,float x,float z)
{
    const float start=.15f,range=.7f,scale=.8f,one=1; long double tilt; float result;
    __asm__ volatile("flds %1; fabs; flds %2; fabs; fucomi %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fstpt %0"
        : "=m"(tilt) : "m"(x),"m"(z) : "cc","st","st(1)");
    if (!(tilt>start)) return speed;
    __asm__ volatile("fldt %1; fsubs %2; fdivs %3; flds %4; fxch %%st(1); "
        "fucomi %%st(1); fcmovnbe %%st(1),%%st; fmuls %5; fsubrp; fmuls %6; fstps %0"
        : "=m"(result) : "m"(tilt),"m"(start),"m"(range),"m"(one),"m"(scale),"m"(speed)
        : "cc","st","st(1)");
    return result;
}
// ELF 002AB3F8..002AB488: keep the response in extended format until sign selection.
static float throttleOracle(float speed,float length,float reference)
{
    const float three=3,fifteen=15,one=1; long double response; float result;
    __asm__ volatile("flds %2; fmuls %3; fsubrs %1; fdivs %4; "
        "flds %5; fxch %%st(1); fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); "
        "flds %1; fdivs %6; faddp; fstpt %0"
        : "=m"(response) : "m"(speed),"m"(length),"m"(reference),"m"(three),"m"(one),"m"(fifteen)
        : "cc","st","st(1)");
    response=clampOracle(response);
    if (response!=0 && 1.5f>std::fabs(length)) {
        // ELF 002AB472..002AB486: ordered positive/negative tests, unordered selects zero.
        unsigned char positive,negative;
        __asm__ volatile("fldt %2; fldz; fxch %%st(1); fucomip %%st(1); seta %0; "
            "fstp %%st(0); fldt %2; fldz; fucomip %%st(1); seta %1; fstp %%st(0)"
            : "=qm"(positive),"=qm"(negative) : "m"(response) : "cc","st","st(1)");
        return positive ? 1 : negative ? -1 : 0;
    }
    __asm__ volatile("fldt %1; fstps %0" : "=m"(result) : "m"(response) : "st");
    return result;
}
// ELF 002AB0D5..002AB10E, entered only with mode zero.
static float pivotOracle(float angle)
{
    const float three=3,one=1; float result;
    __asm__ volatile("flds %1; fabs; fmuls %2; fabs; flds %3; fxch %%st(1); "
        "fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); fstps %0"
        : "=m"(result) : "m"(angle),"m"(three),"m"(one) : "cc","st","st(1)");
    return result;
}
// ELF 002CE529..002CE539, including the unordered minimum selection.
static long double minimumOracle(float previous,float y,long double ground)
{
    long double result;
    __asm__ volatile("fldt %3; fsubrs %2; flds %1; fucomi %%st(1); "
        "fcmovnbe %%st(1),%%st; fstp %%st(1); fstpt %0"
        : "=m"(result) : "m"(previous),"m"(y),"m"(ground) : "cc","st","st(1)");
    return result;
}
// ELF 002CE554..002CE561: the final selected altitude is not spilled before doubling.
static float heightOracle(float clearance,long double lowest)
{
    float result;
    __asm__ volatile("fldt %2; fsubrs %1; fld %%st(0); faddp; fstps %0"
        : "=m"(result) : "m"(clearance),"m"(lowest) : "st","st(1)");
    return result;
}
#endif
static void run(unsigned block)
{
#if defined(__x86_64__)
    unsigned state=0x6384a1u;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned sample=0; sample<20000; ++sample) {
            float a[10];
            for (float& v : a) {
                state=state*1664525u+1013904223u;
                const unsigned bits=(state&0x807fffffu)|((state%250u+2u)<<23);
                std::memcpy(&v,&bits,4);
            }
            if (sample%29==0) a[1]=std::numeric_limits<float>::quiet_NaN();
            if (sample%31==0) a[3]=std::numeric_limits<float>::infinity();
            if (block==0) equal(static_cast<float>(n::averagePitch(a)),averageOracle(a));
            if (block==1) {
                const bool soldier=sample&1,last=sample&2;
                require(n::arrived(a[0],a[1],a[2],a[3],a[4],a[5],soldier,.5f,a[6],last,a[7])
                        ==arrivedOracle(a,soldier,a[6],last,a[7]));
            }
            if (block==2) {
                const Vec3 b={a[3],a[4],a[5]};
                const long double expected=distanceOracle(a,b),actual=n::distanceSquared(a,b);
                require(actual==expected || (std::isnan(actual)&&std::isnan(expected)));
            }
            if (block==3) {
                Vec3 input={a[0],a[1],a[2]},actual={},expected={};
                const long double sine=static_cast<long double>(a[3])+static_cast<long double>(a[4]);
                p::rotated(input,actual,a[5],sine); rotateOracle(input,expected,a[5],sine);
                equal(actual.x,expected.x); equal(actual.z,expected.z);
                actual=input; expected=input;
                p::rotated(actual,actual,a[5],sine); rotateOracle(expected,expected,a[5],sine);
                equal(actual.x,expected.x); equal(actual.z,expected.z);
            }
            if (block==4) {
                equal(p::carSlope(a[0],a[1],a[2]),slopeOracle(a[0],a[1],a[2]));
                equal(p::carThrottle(a[0],a[1],a[2]),throttleOracle(a[0],a[1],a[2]));
                equal(p::carPivot(a[0],0),pivotOracle(a[0]));
                const long double scaled=static_cast<long double>(a[0])*3;
                equal(p::carTurn(a[0]),static_cast<float>(clampOracle(scaled)));
            }
            if (block==5) {
                const long double ground=a[2],expected=minimumOracle(a[0],a[1],ground);
                const long double actual=p::planeMinimum(a[0],a[1],ground);
                require(actual==expected || (std::isnan(actual)&&std::isnan(expected)));
                equal(p::planeHeightError(a[3],actual),heightOracle(a[3],expected));
            }
        }
    }
    if (block==1) {
        const float nan=std::numeric_limits<float>::quiet_NaN();
        volatile float zero=0,near=.75f,one=1;
        require(n::arrived(zero,nan,0,0,0,0,true,.5f,2,false,0));
        require(n::arrived(near,0,0,0,0,0,false,.5f,nan,false,0));
        require(!n::arrived(one,0,0,0,0,0,false,.5f,nan,false,0));
    }
    if (block==4) {
        const float nan=std::numeric_limits<float>::quiet_NaN();
        require(p::sign(nan)==0 && std::isnan(p::carTurn(nan)));
        require(p::carThrottle(nan,0,1)==0);
        require(std::isnan(p::carThrottle(nan,nan,1)));
    }
    std::printf("AI navigation arithmetic block %u: %u checks passed\n",block,checks); std::fflush(stdout);
#endif
}
int main()
{
#if !defined(__x86_64__)
    std::fputs("AI navigation arithmetic requires x86_64 instruction oracles\n",stderr); return 77;
#else
    for (unsigned block=0; block<6; ++block) {
        const pid_t child=fork(); if (child<0) return 1;
        if (child==0) { run(block); std::_Exit(0); }
        int status=0; if (waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status)) return 1;
    }
    std::puts("AI navigation arithmetic: all independent blocks passed");
#endif
}
