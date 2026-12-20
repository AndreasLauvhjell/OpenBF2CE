// [TEMP] [CHOSEN, not recovered] Independent instruction cases for target updates and static aim.
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/Aimer.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/Platform/X87Compat.h"
#include <cerrno>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::ai;
namespace dice { namespace hfe { namespace ai {
IBFTimer::IBFTimer() {} IBFTimer::~IBFTimer() {}
}}}
static unsigned checks;
static void equal(const char* address,long double actual,long double expected)
{
    ++checks;
    if (actual==expected || (std::isnan(actual)&&std::isnan(expected))) return;
    std::fprintf(stderr,"Aimer event at ELF %s: actual %.21Lg expected %.21Lg\n",address,actual,expected);
    std::fflush(stderr);std::abort();
}
#if defined(__x86_64__)
static std::uint32_t randomState=0x48e01b32;
static float sample(unsigned i)
{
    const float edges[]={0,-0.0f,1,-1,1e-20f,1e20f,1.00000011920928955078125f,
        std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::quiet_NaN()};
    if (i<sizeof(edges)/sizeof(*edges)) return edges[i];
    randomState=randomState*1664525+1013904223;
    return static_cast<float>(static_cast<std::int32_t>(randomState))/65536;
}
static long double root(long double value)
{
    long double result;
    __asm__ volatile("fsqrt":"=t"(result):"0"(value));
    return std::isnan(result) ? ::sqrtf(static_cast<float>(value)) : result;
}
static long double library(bf2x87::transcendental::Op op,float argument)
{
    // Only the chosen library answer is shared; arguments and consumption are independent.
    const auto bits=bf2x87::libraryResult(op,argument);
    long double value=0;std::memcpy(&value,&bits.sig,8);
    std::memcpy(reinterpret_cast<unsigned char*>(&value)+8,&bits.se,2);
    return value;
}
static float storedLibrary(bf2x87::transcendental::Op op,float argument)
{
    // The fixed library policy rounds its stored answers to nearest/even.
    // Keep the surrounding instruction arithmetic in the selected rounding mode.
    const long double value=library(op,argument);
    const int mode=std::fegetround();std::fesetround(FE_TONEAREST);
    volatile float stored=static_cast<float>(value);
    std::fesetround(mode);return stored;
}
static Vec3 normalized(Vec3 value)
{
    // ELF 001C731C..001C7394: live unit test, binary32 zero test, live reciprocal.
    volatile long double sum=static_cast<long double>(value.y)*value.y;
    sum=sum+static_cast<long double>(value.x)*value.x;
    sum=sum+static_cast<long double>(value.z)*value.z;
    volatile long double unit=sum-1;
    if (static_cast<long double>(1.1920929e-07f)>std::fabs(unit)) return value;
    const float copy=static_cast<float>(sum);
    if (1.1920929e-07f>std::fabs(copy)) return {0,0,0};
    volatile long double inverse=1.0L/root(sum);
    return {static_cast<float>(value.x*inverse),static_cast<float>(value.y*inverse),static_cast<float>(inverse*value.z)};
}
static Vec3 predicted(const Aimer& aim,double time)
{
    // ELF 001C878D..001C8836: X remains live after publication; Y/Z reload their float copies.
    volatile long double elapsed=static_cast<long double>(time)-aim.m_time;
    const float dt=aim.m_grenade ? 2.8f : static_cast<float>(elapsed);
    volatile long double x=static_cast<long double>(aim.m_targetVelocity.x)*dt;
    x=x+aim.m_relativePos.x;
    volatile long double y=static_cast<long double>(aim.m_targetVelocity.y)*dt;
    y=y+aim.m_relativePos.y;
    volatile long double z=static_cast<long double>(dt)*aim.m_targetVelocity.z;
    z=z+aim.m_relativePos.z;
    Vec3 out={static_cast<float>(x),static_cast<float>(y),static_cast<float>(z)};
    if (aim.m_grenade&&!aim.m_flag69) {
        volatile long double correction=static_cast<long double>(aim.m_relativePos.x)*static_cast<long double>(.1f);
        x=x-correction;out.x=static_cast<float>(x);
        correction=static_cast<long double>(aim.m_relativePos.y)*static_cast<long double>(.1f);
        y=static_cast<long double>(out.y)-correction;out.y=static_cast<float>(y);
        correction=static_cast<long double>(aim.m_relativePos.z)*static_cast<long double>(.1f);
        z=static_cast<long double>(out.z)-correction;out.z=static_cast<float>(z);
    }
    return out;
}
static bool staticAim(const Aimer& aim,Vec3& direction)
{
    using bf2x87::transcendental::Op;
    // ELF 001C79AC..001C7AFB: only horizontal distance and argument/result copies store.
    volatile long double square=static_cast<long double>(aim.m_relativePos.x)*aim.m_relativePos.x;
    square=square+static_cast<long double>(aim.m_relativePos.z)*aim.m_relativePos.z;
    const float horizontal=static_cast<float>(root(square));
    volatile long double speed=static_cast<long double>(aim.m_speed)*aim.m_speed;
    volatile long double a=static_cast<long double>(horizontal)*horizontal;
    a=a*-static_cast<long double>(aim.m_gravity);
    volatile long double denominator=speed+speed;a=a/denominator;
    volatile long double b=-static_cast<long double>(horizontal);
    volatile long double disc=b*b;
    volatile long double product=a*4.0L,shifted=a+aim.m_relativePos.y;
    product=product*shifted;disc=disc-product;
    if (0>disc) return false;
    if (std::isnan(disc)) { a=static_cast<float>(a);b=static_cast<float>(b); }
    volatile long double r=root(disc);denominator=a+a;
    volatile long double q=r-b;q=q/denominator;const float firstArgument=static_cast<float>(q);
    q=-b-r;q=q/denominator;const float secondArgument=static_cast<float>(q);
    const float first=storedLibrary(Op::Atanf,firstArgument);
    volatile long double second=library(Op::Atanf,secondArgument);
    const float angle=static_cast<float>(second>first ? second : static_cast<long double>(first));
    q=library(Op::ScalarCos,angle);q=q/horizontal;
    volatile long double x=static_cast<long double>(aim.m_relativePos.x)*q;
    const float savedX=static_cast<float>(x),savedQuotient=static_cast<float>(q);
    const float y=storedLibrary(Op::ScalarSin,angle);
    volatile long double z=static_cast<long double>(savedQuotient)*aim.m_relativePos.z;
    direction={savedX,y,static_cast<float>(z)};return true;
}
static bool grenadeTurnInstructions(const float (&values)[5],float (&result)[4])
{
    volatile float zero=0,half=.5f;unsigned char refused;
    // 001C7BA2..001C7BAD: 0 >= up refuses only when ordered.
    __asm__ volatile("flds %1; flds %2; fucomip %%st(1); fstp %%st(0); setae %0"
        :"=qm"(refused):"m"(values[1]),"m"(zero):"cc","st","st(1)");
    if (refused) return false;
    float scratch[6]={};
    // 001C7BB3..001C7C22, including the non-popping time and scratch stores.
    __asm__ volatile(
        ".intel_syntax noprefix\n"
        "fld dword ptr [rdi+4]; fmul dword ptr [rdi+12]\n"
        "fld dword ptr [rdi+16]; fchs; fdivr st,st(1); fxch st(1)\n"
        "fmul dword ptr [rax]; fxch st(1); fst dword ptr [rsi+12]\n"
        "fld dword ptr [rdi]; fld dword ptr [rdi+4]; fxch st(3)\n"
        "fmul st,st(2); fxch st(1); fmul st,st(2)\n"
        "fld dword ptr [rdi+8]; fxch st(4); fmul st,st(3); fxch st(4)\n"
        "fmulp st(3),st\n"
        "fst dword ptr [rdx]; fxch st(3); fst dword ptr [rdx+4]\n"
        "fxch st(2); fst dword ptr [rdx+8]\n"
        "fld dword ptr [rdi+12]; fmul st(4),st; fmul st(1),st; fmulp st(3),st\n"
        "fxch st(3); fst dword ptr [rdx+12]; fxch st(3); fst dword ptr [rdx+16]\n"
        "fxch st(2); fstp dword ptr [rdx+20]; fxch st(2)\n"
        "fstp dword ptr [rsi]; fstp dword ptr [rsi+8]; fstp dword ptr [rsi+4]\n"
        ".att_syntax prefix\n"
        : :"D"(values),"S"(result),"d"(scratch),"a"(&half)
        :"memory","st","st(1)","st(2)","st(3)","st(4)");
    return true;
}

static void grenadeTurnCases()
{
    std::fesetround(FE_TONEAREST);
    unsigned different=0;
    for (unsigned i=0;i<2048;++i) {
        volatile float x=sample(i),y=sample(i+1),z=sample(i+2);
        volatile float speed=std::fabs(sample(i+3))+.37f,gravity=-9.81f;
        const float values[5]={x,y,z,speed,gravity};
        float expected[4]={7,8,9,11};
        const bool ok=grenadeTurnInstructions(values,expected);
        Aimer aim;aim.m_speed=speed;aim.m_gravity=gravity;
        const Vec3 direction={x,y,z};Vec3 actual={7,8,9};float time=11;
        equal("001C7BAD grenade entry",aim.getTurnPointForGrenade(direction,actual,time),ok);
        equal("001C7BD7 grenade time",time,expected[3]);
        equal("001C7C1D grenade X",actual.x,expected[0]);
        equal("001C7C22 grenade Y",actual.y,expected[1]);
        equal("001C7C1F grenade Z",actual.z,expected[2]);
        volatile float upward=y*speed,t=upward/-gravity,oldX=x*t;
        oldX=oldX*speed;
        if (ok&&std::isfinite(expected[0])&&std::isfinite(oldX))
            different+=expected[0]!=oldX;
    }
    equal("001C7BD7 live grenade quotient discriminator",different>0,true);
}

static void run(unsigned block)
{
    if (block==3) {
        grenadeTurnCases();
        std::printf("Aimer event block %u: %u checks passed\n",block,checks);std::fflush(stdout);
        return;
    }
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<2048;++i) {
            Aimer aim;
            const Vec3 position={sample(i),sample(i+1),sample(i+2)},
                       velocity={sample(i+3),sample(i+4),sample(i+5)},
                       shooter={sample(i+6),sample(i+7),sample(i+8)};
            if (block==0) {
                Mat4 transform;
                for (unsigned j=0;j<16;++j) transform.m[j]=sample(i+j+1);
                equal("001C7460",aim.setTargetData(position,velocity,shooter,i&1 ? &transform : nullptr,13.25),true);
                const Vec3 expected=normalized(position);
                equal("001C738E/001C7489",aim.m_relativeDir.x,expected.x);
                equal("001C7391/001C7497",aim.m_relativeDir.y,expected.y);
                equal("001C7394/001C749A",aim.m_relativeDir.z,expected.z);
                equal("001C72FF",aim.m_nSamples,1);equal("001C73EC",aim.m_time,13.25);
                for (unsigned j=0;j<3;++j) {
                    float expectedForward=j==2 ? 1 : 0;
                    if (i&1) {
                        volatile long double lane=0.0L*transform.m[j];
                        lane=lane+0.0L*transform.m[j+4];lane=lane+1.0L*transform.m[j+8];
                        expectedForward=static_cast<float>(lane);
                    }
                    equal("001C744A/001C7457/001C745A",(&aim.m_forward.x)[j],expectedForward);
                }
            } else if (block==1) {
                aim.m_relativePos=position;aim.m_targetVelocity=velocity;
                aim.m_time=13.25;aim.m_grenade=(i&1)!=0;aim.m_flag69=(i&2)!=0;
                const double time=13.25+static_cast<double>(sample(i+9))/131072;
                const Vec3 expected=predicted(aim,time);Vec3 actual;
                aim.getPredictedTargetPosition(time,actual);
                equal("001C87E9/001C882F",actual.x,expected.x);
                equal("001C87ED/001C8833",actual.y,expected.y);
                equal("001C87F0/001C8836",actual.z,expected.z);
            } else {
                aim.m_relativePos={position.x/512,position.y/512,position.z/512};
                aim.m_speed=i%13 ? std::fabs(velocity.x)+1 : 1;aim.m_gravity=-9.81f;
                Vec3 expected={7,8,9},actual={7,8,9},target;
                const bool ok=staticAim(aim,expected);
                equal("001C7B05/001C7B50",aim.getStaticFiringDirection(actual,target),ok);
                equal("001C7AFD",actual.x,expected.x);equal("001C7AFF",actual.y,expected.y);
                equal("001C7B02",actual.z,expected.z);equal("001C79A4",target.x,aim.m_relativePos.x);
            }
        }
    }
    std::printf("Aimer event block %u: %u checks passed\n",block,checks);std::fflush(stdout);
}
#endif
int main()
{
#if !defined(__x86_64__)
    std::fputs("Aimer event instruction cases require native binary80\n",stderr);return 77;
#else
    unsigned failures=0;
    for (unsigned block=0;block<4;++block) {
        const pid_t child=fork();
        if (child<0) { std::perror("Aimer event fork");++failures;continue; }
        if (!child) { run(block);std::_Exit(0); }
        int status=0;pid_t waited;
        do { waited=waitpid(child,&status,0); } while (waited<0&&errno==EINTR);
        if (waited!=child||!WIFEXITED(status)||WEXITSTATUS(status)) {
            std::fprintf(stderr,"Aimer event block %u failed (status 0x%x)\n",block,status);++failures;
        }
    }
    if (failures) return 1;
    std::puts("Aimer event arithmetic: all independent blocks passed");
#endif
}
