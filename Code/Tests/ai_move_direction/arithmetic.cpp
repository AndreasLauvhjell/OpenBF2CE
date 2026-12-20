// [TEMP] [CHOSEN, not recovered] Expectations use original ELF instructions, not the helper.
#include "../../BF2/AI/AIDLL/AI/AIUtils/MoveDirectionArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/ObstacleSpaceArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/PlanArithmetic.h"
#include <cerrno>
#include <cfenv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <sys/wait.h>
#include <unistd.h>
using dice::hfe::Vec2;
using dice::hfe::Vec3;
namespace a=dice::hfe::ai::move_direction_arithmetic;
static unsigned checks;
static void require(bool condition,const char* address)
{
    ++checks;
    if (!condition) { std::fprintf(stderr,"AI move direction assertion %u at ELF %s\n",checks,address); std::abort(); }
}
static void equal(float actual,float expected,const char* address)
{ require(std::memcmp(&actual,&expected,4)==0 || (std::isnan(actual)&&std::isnan(expected)),address); }
#if defined(__x86_64__)
// ELF 001D5B11..001D5B3B: the component stores do not pop the differences.
static long double differenceOracle(Vec2& out,const Vec2& left,const Vec2& right)
{
    long double result;
    __asm__ volatile("flds 0(%2); fsubs 0(%3); fsts 0(%1); fmul %%st(0); "
        "flds 4(%2); fsubs 4(%3); fsts 4(%1); fmul %%st(0); faddp; fstpt %0"
        : "=m"(result) : "r"(&out),"r"(&left),"r"(&right) : "memory","st","st(1)");
    return result;
}
// ELF 001D5F8D..001D5FCD and 001D6011..001D6068: only the latter zero test spills.
static void normalizeOracle(Vec2& out,long double x,long double y,bool storedZero)
{
    long double sum,unitError; const float one=1; float zeroCopy;
    __asm__ volatile("fldt %2; fsts 0(%1); fmul %%st(0); "
        "fldt %3; fsts 4(%1); fmul %%st(0); faddp; fstpt %0"
        : "=m"(sum) : "r"(&out),"m"(x),"m"(y) : "memory","st","st(1)");
    __asm__ volatile("fldt %1; fsubs %2; fabs; fstpt %0"
        : "=m"(unitError) : "m"(sum),"m"(one) : "st");
    if (1.1920929e-07f>unitError) return;
    long double zeroTest=sum;
    if (storedZero) {
        __asm__ volatile("fldt %1; fstps %0" : "=m"(zeroCopy) : "m"(sum) : "st");
        zeroTest=zeroCopy;
    }
    if (1.4210855e-14f>std::fabs(zeroTest)) { out.x=out.y=0; return; }
    __asm__ volatile("flds %2; fldt %1; fsqrt; fdivrp; "
        "flds 0(%0); fmul %%st(1); fstps 0(%0); fmuls 4(%0); fstps 4(%0)"
        : : "r"(&out),"m"(sum),"m"(one) : "memory","st","st(1)");
}
// ELF 001D62EE..001D6313.
static void scaleOracle(Vec2& out,float distance)
{
    const float one=1;
    __asm__ volatile("flds %1; fdivrs %2; flds 0(%0); fmul %%st(1); "
        "fstps 0(%0); fmuls 4(%0); fstps 4(%0)"
        : : "r"(&out),"m"(distance),"m"(one) : "memory","st","st(1)");
}
// ELF 001D6080..001D608E.
static bool straightOracle(const Vec2& avoid,const Vec2& obstacle)
{
    unsigned char result; const float limit=.05f;
    __asm__ volatile("flds 0(%1); fmuls 0(%2); flds 4(%1); fmuls 4(%2); "
        "faddp; flds %3; fucomip %%st(1); fstp %%st(0); setbe %0"
        : "=qm"(result) : "r"(&avoid),"r"(&obstacle),"m"(limit) : "cc","memory","st","st(1)");
    return result;
}
// ELF 001D5E8C..001D5EC5: the branch is JB, including unordered.
static bool sprintFocusOracle(const Vec2& target)
{
    unsigned char result;
    float saved;
    const float zero=0, epsilon=1.1920929e-07f;
    __asm__ volatile("flds 0(%2); fsubs %3; fabs; "
        "flds 4(%2); fsubs %3; fstps %1; flds %1; fabs; faddp; "
        "flds %4; fucomip %%st(1); fstp %%st(0); setb %0"
        : "=qm"(result), "=m"(saved) : "r"(&target), "m"(zero), "m"(epsilon), "m"(*(const float(*)[2])&target)
        : "cc", "st", "st(1)");
    return result;
}
static void movementCases()
{
    const int original=std::fegetround();
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec2 cases[]={{0,0},{1,0},{3,4},{.05f,1},{1e-8f,1e-8f},
        {1e-20f,-1e-20f},{1e30f,-1e30f},{nan,1},{-0.0f,0}};
    const int modes[]={FE_TONEAREST};
    for (int mode:modes) {
        require(std::fesetround(mode)==0,"001D5B11");
        // The live sum exceeds epsilon although its binary32 copy equals epsilon.
        // Unordered must also take the sprint-focus branch.
        const Vec2 focusCases[]={{1.1920929e-07f,0x1p-50f},{nan,0},{0,nan},{0,0},
                                 {1.1920929e-07f,0},{-1.1920929e-07f,-0x1p-50f}};
        for (const Vec2& target:focusCases)
            require(a::needsSprintFocus(target)==sprintFocusOracle(target),"001D5EC5");
        require(a::needsSprintFocus({nan,0}),"001D5EC5 unordered X");
        require(a::needsSprintFocus({0,nan}),"001D5EC5 unordered Y");
        require(a::needsSprintFocus(focusCases[0]),"001D5EC5 live sum above epsilon");
        for (const Vec2& left:cases) for (const Vec2& right:cases) {
            Vec2 actual,expected;
            const a::R sum=a::difference(actual,left,right);
            const long double oracle=differenceOracle(expected,left,right);
            equal(actual.x,expected.x,"001D5B30"); equal(actual.y,expected.y,"001D5B36");
            require(sum==oracle || (std::isnan(sum)&&std::isnan(oracle)),"001D5B3B");
            // Feed the original live differences, rather than their binary32 stores.
            const long double x=static_cast<long double>(left.x)-right.x;
            const long double y=static_cast<long double>(left.y)-right.y;
            for (bool stored:{false,true}) {
                a::normalize(actual,x,y,stored); normalizeOracle(expected,x,y,stored);
                equal(actual.x,expected.x,"001D6238"); equal(actual.y,expected.y,"001D624F");
            }
            require(a::straight(left,right)==straightOracle(left,right),"001D608E");
            actual=left; expected=left;
            volatile float distance=3.0f;
            a::scale(actual,distance); scaleOracle(expected,distance);
            equal(actual.x,expected.x,"001D6311"); equal(actual.y,expected.y,"001D6313");
        }
    }
    std::fesetround(original);
    std::printf("AI move direction arithmetic: %u checks passed\n",checks);
}

// ELF 002AF269..002AF4BD. Extended locals model the live registers; the
// dot's first two stages and the sign-test copy have explicit FSTPS stores.
static void spaceOracle(const Vec3& position,const Vec3& origin,const Vec3& direction,
                        float radius,float& front,float& back)
{
    long double x,y,z,along; float first,second,storedAlong;
    __asm__ volatile("flds 0(%3); fsubs 0(%4); fstpt %0; "
        "flds 4(%3); fsubs 4(%4); fstpt %1; flds 8(%3); fsubs 8(%4); fstpt %2"
        : "=m"(x),"=m"(y),"=m"(z) : "r"(&position),"r"(&origin) : "memory","st");
    __asm__ volatile("fldt %1; fmuls 0(%2); fstps %0" : "=m"(first) : "m"(x),"r"(&direction) : "memory","st");
    __asm__ volatile("fldt %1; fmuls 4(%3); fadds %2; fstps %0"
        : "=m"(second) : "m"(y),"m"(first),"r"(&direction) : "memory","st");
    __asm__ volatile("fldt %1; fmuls 8(%3); fadds %2; fstpt %0"
        : "=m"(along) : "m"(z),"m"(second),"r"(&direction) : "memory","st");
    __asm__ volatile("fldt %1; fstps %0" : "=m"(storedAlong) : "m"(along) : "st");
    const bool positive=along>0;
    float& bound=positive ? front : back;
    const long double signedAlong=positive ? storedAlong : -storedAlong;
    if (signedAlong>static_cast<long double>(radius)+bound) return;
    const long double dx=x-static_cast<long double>(direction.x)*storedAlong;
    const long double dy=y-static_cast<long double>(direction.y)*storedAlong;
    const long double dz=z-static_cast<long double>(direction.z)*storedAlong;
    long double distance,half,space;
    __asm__ volatile("fldt %1; fmul %%st(0); fldt %2; fmul %%st(0); "
        "faddp; fldt %3; fmul %%st(0); faddp; fsqrt; fstpt %0"
        : "=m"(distance) : "m"(dx),"m"(dy),"m"(dz) : "st","st(1)");
    if (distance>radius) return;
    const long double distanceSquare=distance*distance;
    __asm__ volatile("fldt %1; fchs; flds %2; fmul %%st(0); faddp; fsqrt; fstpt %0"
        : "=m"(half) : "m"(distanceSquare),"m"(radius) : "st","st(1)");
    __asm__ volatile("fldt %1; fchs; fldt %2; faddp; fstpt %0"
        : "=m"(space) : "m"(half),"m"(signedAlong) : "st","st(1)");
    if (!(space>bound)) __asm__ volatile("fldt %1; fstps %0" : "=m"(bound) : "m"(space) : "st");
}
static void spaceCases()
{
    namespace o=dice::hfe::ai::obstacle_space_arithmetic;
    const int original=std::fegetround();
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 positions[]={{0,0,0},{1,2,3},{-1,-2,-3},{1e-20f,1e-12f,1e-6f},{1e12f,-1e10f,.125f},{nan,0,0}};
    const Vec3 directions[]={{1,0,0},{0,0,1},{.6f,0,.8f},{.33333334f,.66666669f,-.66666669f},{nan,0,1}};
    const float radii[]={0,.25f,2,1000000,nan};
    const int modes[]={FE_TONEAREST};
    for (int mode:modes) {
        require(std::fesetround(mode)==0,"002AF269");
        for (const Vec3& p:positions) for (const Vec3& origin:positions)
            for (const Vec3& d:directions) for (float radius:radii) {
                float front=10,back=20,expectedFront=front,expectedBack=back;
                o::update(p,origin,d,radius,front,back);
                spaceOracle(p,origin,d,radius,expectedFront,expectedBack);
                equal(front,expectedFront,"002AF3A1"); equal(back,expectedBack,"002AF4BB");
            }
    }
    std::fesetround(original);
    std::printf("AI obstacle space arithmetic: %u checks passed\n",checks);
}
// ELF 002AACC8..002AACF2: Y/X sum and then Z; only the final answer spills.
static float forwardOracle(const Vec3& speed,const Vec3& facing)
{
    float result;
    __asm__ volatile("flds 4(%1); fmuls 4(%2); flds 0(%1); fmuls 0(%2); "
        "faddp; flds 8(%1); fmuls 8(%2); faddp; fstps %0"
        : "=m"(result) : "r"(&speed),"r"(&facing) : "memory","st","st(1)");
    return result;
}
static void boatCases()
{
    namespace p=dice::hfe::ai::plan_arithmetic;
    const int original=std::fegetround();
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 cases[]={{0,0,0},{1,2,3},{-1,-2,-3},{1e-20f,1e-12f,1e-6f},
        {1e12f,-1e10f,.125f},{nan,0,0},{16777216,1,-16777216},{1,1,1}};
    const int modes[]={FE_TONEAREST};
    for (int mode:modes) {
        require(std::fesetround(mode)==0,"002AACC8");
        for (const Vec3& speed:cases) for (const Vec3& facing:cases)
            equal(p::forwardSpeed(speed,facing),forwardOracle(speed,facing),"002AACF2");
    }
    std::fesetround(original);
    std::printf("AI boat reset arithmetic: %u checks passed\n",checks);
}
int main()
{
    unsigned failed=0;
    for (unsigned block=0;block<3;++block) {
        const pid_t child=fork();
        if (child<0) { std::perror("AI movement arithmetic fork"); ++failed; continue; }
        if (!child) {
            if (block==0) movementCases(); else if (block==1) spaceCases(); else boatCases();
            std::fflush(stdout); std::_Exit(0);
        }
        int status=0; pid_t waited;
        do { waited=waitpid(child,&status,0); } while (waited<0 && errno==EINTR);
        if (waited!=child || !WIFEXITED(status) || WEXITSTATUS(status)) {
            std::fprintf(stderr,"AI movement arithmetic block %u failed (status %d)\n",block,status); ++failed;
        }
    }
    if (failed) return 1;
    std::puts("AI movement arithmetic: 3 blocks passed");
}
#else
int main() { std::puts("AI move direction instruction oracle requires x86_64"); return 77; }
#endif
