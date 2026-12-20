// [TEMP] [CHOSEN, not recovered] Independent x87 instruction cases for AI tick expressions.
#include "../../BF2/AI/AIDLL/AI/AIUtils/MediumArithmetic.h"
#include "../ai_numeric_equal.h"
#include "../ai_instruction_number.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/MouseArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/LibraryArgumentArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/NavigationArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/MovementTickArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/EventArithmetic.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/CameraArithmetic.h"
#include <cerrno>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <initializer_list>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using ai_fixture::InstructionNumber;
namespace t=dice::hfe::ai::tick_arithmetic;
namespace m=dice::hfe::ai::medium_arithmetic;
static unsigned checks;
template<class A,class B> static void equal(const char* address,A a,B b)
{
    ++checks;
    const long double x=static_cast<long double>(a),y=static_cast<long double>(b);
    if (ai_fixture::sameNumber(a,b)) return;
    std::fprintf(stderr,"AI tick arithmetic at ELF %s: actual %.21Lg expected %.21Lg\n",address,x,y);
    std::fflush(stderr); std::abort();
}
#if defined(__x86_64__)
// ELF 002AA311..002AA33A / 002ABC31..002ABC51 / 002B0008..002B002A.
static long double dot(const Vec3& a,const Vec3& b)
{
    long double r;
    __asm__ volatile("flds 4(%1); fmuls 4(%2); flds 0(%1); fmuls 0(%2); faddp; "
                     "flds 8(%1); fmuls 8(%2); faddp; fstpt %0"
        : "=m"(r) : "r"(&a),"r"(&b),"m"(*(const float(*)[3])&a),"m"(*(const float(*)[3])&b) : "st","st(1)");
    return r;
}
// ELF 002AA102..002AA170: binary32 stores at each accumulating stage.
static float yaw(const Vec3& a,const Vec3& b)
{
    float r;
    __asm__ volatile("flds 0(%1); fmuls 0(%2); fstps %0; flds 4(%1); fmuls 4(%2); "
                     "fadds %0; fstps %0; flds 8(%1); fmuls 8(%2); fadds %0; fstps %0"
        : "=m"(r) : "r"(&a),"r"(&b),"m"(*(const float(*)[3])&a),"m"(*(const float(*)[3])&b) : "st");
    return r;
}
// ELF 002B59A0..002B59F2: live differences times one live reciprocal.
static Vec3 acceleration(const Vec3& a,const Vec3& b,float dt)
{
    Vec3 r; const float one=1;
    __asm__ volatile("flds %3; fdivs %4; flds 0(%1); fsubs 0(%2); fmul %%st(1); fstps 0(%0); "
                     "flds 4(%1); fsubs 4(%2); fmul %%st(1); fstps 4(%0); "
                     "flds 8(%1); fsubs 8(%2); fmulp; fstps 8(%0)"
        : : "r"(&r),"r"(&a),"r"(&b),"m"(one),"m"(dt) : "memory","st","st(1)");
    return r;
}
// ELF 002BA71D..002BA78A / 002BC670..002BC6DD: differences store without popping.
static float delta(const Vec2& a,const Vec2& b,Vec2& out)
{
    long double sum; float r;
    __asm__ volatile("flds 0(%2); fsubs 0(%3); fsts 0(%4); fmul %%st(0); "
                     "flds 4(%2); fsubs 4(%3); fsts 4(%4); fmul %%st(0); faddp; "
                     "fstpt %1; fldt %1; fsqrt; fstps %0"
        : "=m"(r),"=m"(sum) : "r"(&a),"r"(&b),"r"(&out) : "memory","st","st(1)");
    if (std::isnan(r)) r=::sqrtf(static_cast<float>(sum));
    return r;
}
// ELF 002AA28A..002AA2E5: turn's first product spills; both comparisons remain live.
static float pivot(const Vec2& n,const Vec2& f,const Vec2& d,float& alignment)
{
    float x; long double turn,along;
    __asm__ volatile("flds 0(%3); fmuls 0(%5); fstps %0; flds 4(%3); fmuls 4(%5); "
                     "fadds %0; fstpt %1; flds 4(%4); fmuls 4(%5); "
                     "flds 0(%4); fmuls 0(%5); faddp; fstpt %2"
        : "=m"(x),"=m"(turn),"=m"(along) : "r"(&n),"r"(&f),"r"(&d),
          "m"(*(const float(*)[2])&n),"m"(*(const float(*)[2])&f),"m"(*(const float(*)[2])&d) : "st","st(1)");
    alignment=static_cast<float>(along);
    if (0>=along) turn=turn>0 ? 1 : 0>turn ? -1 : 0;
    return static_cast<float>(turn);
}
// ELF 002AA847..002AA84F / 002AADBC..002AADCA.
static float logArgument(long double v)
{
    float r;const float nine=9,one=1;
    __asm__ volatile("fldt %1; fmuls %2; fadds %3; fstps %0"
        : "=m"(r) : "m"(v),"m"(nine),"m"(one) : "st");
    return r;
}
// ELF 002BA974..002BA98F: the scaled forward dot only stores after both products.
static float scaled(float dot,float up,float scale)
{
    float r;const float minimum=.2f;
    __asm__ volatile("flds %4; flds %1; fucomi %%st(1); fcmovb %%st(1),%%st; "
                     "fstp %%st(1); fmuls %2; fmuls %3; fstps %0"
        : "=m"(r) : "m"(dot),"m"(up),"m"(scale),"m"(minimum) : "cc","st","st(1)");
    return r;
}
static std::uint32_t state=0x93281ab3;
static float sample(unsigned i)
{
    const float edges[]={0,-0.0f,1,-1,.2f,1e-05f,1e-20f,16777216,1.00000011920928955078125f,
        std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::quiet_NaN()};
    if (i<sizeof(edges)/sizeof(*edges)) return edges[i];
    state=1664525*state+1013904223;
    return static_cast<float>(static_cast<std::int32_t>(state))/65536.0f;
}
#include "plane_oracle.h"
#include "car_oracle.h"
#include "heli_oracle.h"
#include "medium_oracle.h"
#include "movement_oracle.h"
#include "camera_oracle.h"
#include "root_oracle.h"
#include "event_oracle.h"
#include "instruction_oracle.h"
#include "knowledge_oracle.h"
#include "event_width_oracle.h"
#include "lying_oracle.h"
#include "run_over_oracle.h"
#include "nav_mesh_oracle.h"
#include "gts_oracle.h"
#include "bridge_oracle.h"
#include "merge_input_oracle.h"
#include "wrapper_oracle.h"
#include "gravity_oracle.h"
#include "movement_instructions.h"
#include "adapter_event_instructions.h"
#include "call_site_oracle.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/PlanCompletionArithmetic.h"
static void postPlanCases()
{
    unsigned earlyStoresDiffer=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (double now:{.13,1.13,1000.13,std::numeric_limits<double>::infinity(),
                         std::numeric_limits<double>::quiet_NaN()}) {
            for (double previous:{-.8700000000000001,-.87,-.8699999999999999,.13,
                                  std::numeric_limits<double>::quiet_NaN()}) {
                const bool expected=friendsInLineRecentInstructions(now,previous);
                equal("001892B3 elapsed store and unordered branch",
                    dice::hfe::ai::plan_completion_arithmetic::friendsInLineRecent(now,previous),expected);
                volatile float early=static_cast<float>(now-previous);
                earlyStoresDiffer+=(early<1.0f)!=expected;
            }
        }
    }
    std::fesetround(FE_TONEAREST);
    equal("001892B3 distinguishes binary32 elapsed",earlyStoresDiffer>0,true);
    const double nan=std::numeric_limits<double>::quiet_NaN();
    equal("001892B3 unordered expires avoidance",
        dice::hfe::ai::plan_completion_arithmetic::friendsInLineRecent(nan,.13),false);
}
static void run(unsigned block)
{
    if (block>=4) {
        if (block==4) planeCases(); else if (block==5) carCases();
        else if (block==6) heliCases(); else if (block==7) mediumCases();
        else if (block==8) movementCases(); else if (block==9) cameraCases();
        else if (block==10) rootCases(); else if (block==11) eventCases();
        else if (block==12) instructionCases(); else if(block==13) knowledgeCases();
        else if(block==14) eventWidthCases(); else if(block==15) lyingCases();
        else if(block==16) runOverCases(); else if(block==17) navMeshCases();
        else if(block==18) gtsCases(); else if(block==19) bridgeCases();
        else if(block==20) mergeInputCases(); else if(block==21) wrapperCases();
        else if(block==22) gravityCases(); else if(block==23) movementInstructionCases();
        else if(block==24) adapterEventCases(); else postPlanCases();
        std::printf("AI tick arithmetic block %u: %u checks passed\n",block,checks);std::fflush(stdout);
        return;
    }
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<12000;++i) {
            const Vec3 a={sample(i),sample(i+1),sample(i+2)},b={sample(i+3),sample(i+4),sample(i+5)};
            if (block==0) {
                equal("002AA33A/002ABC49/002B0020",t::forward(a,b),dot(a,b));
                equal("002AA170",t::boatYaw(a,b),yaw(a,b));
                const Vec3 actual=t::acceleration(a,b,.03f),expected=acceleration(a,b,.03f);
                equal("002B59E4",actual.x,expected.x);equal("002B59EC",actual.y,expected.y);
                equal("002B59F2",actual.z,expected.z);
            } else if (block==1) {
                const Vec2 n={a.x,a.z},f={b.x,b.z},d={a.y,b.y};float aa,ea;
                equal("002AA2E5",t::boatPivot(n,f,d,aa),pivot(n,f,d,ea));
                equal("002AA2C7",aa,ea);
                const InstructionNumber live=dot(a,b);
                equal("002AA84F/002AADCA",t::logArgument(live),logArgument(live));
                // 002AA7B3..002AA7F5: the supplied sine stays live through
                // the yaw product, subtraction and ordered bounds.
                InstructionNumber yaw=a.x;
                if (-1.0L>yaw) yaw=-1.0L;
                else if (yaw>1.0L) yaw=1.0L;
                InstructionNumber response=yaw*static_cast<InstructionNumber>(.1f);
                response=live-response;
                if (-1.0L>response) response=-1.0L;
                else if (response>1.0L) response=1.0L;
                equal("002AA7F5",t::boatTurn(live,a.x),response);
                volatile float one=1;
                const Vec3 unit={one,0,0};
                equal("002B8F18/002B5D83",t::aimError(unit,unit),-1.570796371f);
            } else if (block==2) {
                const Vec2 p={a.x,a.z},q={b.x,b.z};Vec2 actual,expected;
                equal("002BA76D/002BC6C0",m::delta(p,q,actual),delta(p,q,expected));
                equal("002BA735",actual.x,expected.x);equal("002BA73D",actual.y,expected.y);
                // Use a finite dot here: the x87 minimum selection has a distinct unordered arm.
                const float dotValue=std::isfinite(a.x) ? a.x : .5f;
                equal("002BA98F/002BB8CB",m::scaledSpeed(dotValue,b.y,.6f),scaled(dotValue,b.y,.6f));
            } else {
                namespace mouse=dice::hfe::ai::mouse_arithmetic;
                namespace argument=dice::hfe::ai::library_argument_arithmetic;
                InstructionNumber cosine=dot(a,b);
                if (cosine < -1.0L) cosine=-1.0L;
                else if (cosine > 1.0L) cosine=1.0L;
                equal("002CFEA3/002CFF52/002CCFFC",argument::clampedDotArgument(a,b),static_cast<float>(cosine));
                equal("002CFEBD..002CFEE0",argument::dotYXZ(a,b),dot(a,b));
                // ELF 002CD178..002CD236 / 002CD3EE..002CD463.
                auto sign=[](InstructionNumber v) { return v>0 ? 1.0L : v<0 ? -1.0L : 0.0L; };
                InstructionNumber feed=static_cast<InstructionNumber>(a.z)*b.z;
                if (sign(a.x)==sign(b.z)) feed=feed*.5L;
                InstructionNumber change=static_cast<InstructionNumber>(a.x)-a.y;
                change=change*static_cast<InstructionNumber>(b.y);
                InstructionNumber proportional=static_cast<InstructionNumber>(b.x)*a.x;
                InstructionNumber response=change+proportional; response=response+feed;
                equal("002CD236/002CD463",mouse::response(a.x,a.y,b.x,b.y,a.z,b.z),response);
                // ELF 002CD13A..002CD172: only the completed interpolation is stored.
                InstructionNumber limit=4.0L-static_cast<InstructionNumber>(a.x);
                limit=limit*static_cast<InstructionNumber>(b.x); limit=limit+static_cast<InstructionNumber>(a.x);
                equal("002CD15E/002CD172",mouse::skillLimit(a.x,b.x),static_cast<float>(limit));
                InstructionNumber value=response;
                if (std::fabs(static_cast<InstructionNumber>(value))>4.0L) value=sign(value)*4.0L;
                equal("002CD777/002CD597",mouse::saturate(response),value);
                value=value*.5L;
                InstructionNumber scale=static_cast<InstructionNumber>(a.y)*.5L; scale=1.0L-scale;
                value=value*scale;
                if (.01f>std::fabs(static_cast<InstructionNumber>(value)) && value!=0) value=sign(value)*static_cast<InstructionNumber>(.01f);
                if (-2.0L>value) value=-2.0L;
                else if (value>2.0L) value=2.0L;
                const auto actual=bf2x87::mul(bf2x87::mul(mouse::saturate(response),bf2x87::wide(.5f)),
                    bf2x87::sub(bf2x87::wide(1),bf2x87::mul(bf2x87::wide(a.y),bf2x87::wide(.5f))));
                equal("002CD375",mouse::bounded(actual,.01f,2),static_cast<float>(value));
                InstructionNumber bias=0;
                if (-.0001f>a.x) {
                    bias=static_cast<InstructionNumber>(a.x)/-static_cast<InstructionNumber>(.05f);
                    if (!(static_cast<InstructionNumber>(bias)<.75L)) bias=.75L;
                }
                equal("002CD273",mouse::pitchBias(a.x,.05f),bias);
            }
        }
        if (block==3) {
            namespace argument=dice::hfe::ai::library_argument_arithmetic;
            namespace mouse=dice::hfe::ai::mouse_arithmetic;
            unsigned roundedDotsDiffer=0;
            for (unsigned i=0;i<4000;++i) {
                // Keep the dot inside [-.75,.75], so the clamp cannot hide a width error.
                auto component=[]() {
                    state=1664525*state+1013904223;
                    return static_cast<float>(static_cast<std::int32_t>(state))/4294967296.0f;
                };
                const Vec3 a={component(),component(),component()};
                const Vec3 b={component(),component(),component()};
                const InstructionNumber live=dot(a,b); // 002CFE66..002CFE75 / 002CCF2D..002CCF4E
                float expected;
                __asm__ volatile("fldt %1; fstps %0" : "=m"(expected) : "m"(live) : "st");
                equal("002CFEA3/002CFF52/002CCFFC",argument::clampedDotArgument(a,b),expected);
                volatile float x=a.x*b.x,y=a.y*b.y,z=a.z*b.z;
                volatile float xy=x+y,rounded=xy+z;
                roundedDotsDiffer+=rounded!=expected;
            }
            equal("002CFEA3 binary32 dot must differ",roundedDotsDiffer>0,true);
            // 002CD240..002CD268: divide by the sign-flipped float tweak, retaining ST0.
            const float divisor=-.05f;
            for (float bias : {-.0002f,-.003f,-.017f,-.0374f,-.0375f,-.1f,0.0f,
                               std::numeric_limits<float>::quiet_NaN()}) {
                InstructionNumber expected=0;
                if (bias<-.0001f) {
                    __asm__ volatile("flds %1; fdivs %2; fstpt %0"
                        : "=m"(expected) : "m"(bias),"m"(divisor) : "st");
                    if (!(expected<.75L)) expected=.75L;
                }
                equal("002CD25A..002CD273",mouse::pitchBias(bias,.05f),expected);
            }
            // 002CD2DA..002CD33C / 002CD4A0..002CD4EA: nonzero values below minInput
            // select sign(value)*minInput before the final bounds and float store.
            InstructionNumber tiny=1.0L/1048576.0L;
            equal("002CD33C/002CD4EA",mouse::bounded(tiny,.01f,2),.01f);
            equal("002CD33C/002CD4EA",mouse::bounded(-tiny,.01f,2),-.01f);
        }
    }
    std::printf("AI tick arithmetic block %u: %u checks passed\n",block,checks);std::fflush(stdout);
}
#endif
int main()
{
    // Matching NaNs pass, but a changed payload, sign, or finite replacement fails.
    const std::uint32_t patterns[]={0x7fc00001u,0x7fc00002u,0xffc00001u,0x7f800001u};
    float nan[4];std::memcpy(nan,patterns,sizeof(nan));
    if(!ai_fixture::sameNumber(nan[0],nan[0]) ||
       !ai_fixture::sameNumber(static_cast<double>(nan[0]),static_cast<double>(nan[0])) ||
       !ai_fixture::sameNumber(static_cast<long double>(nan[0]),static_cast<long double>(nan[0])) ||
       ai_fixture::sameNumber(nan[0],nan[1]) || ai_fixture::sameNumber(nan[0],nan[2]) ||
       ai_fixture::sameNumber(nan[0],nan[3]) || ai_fixture::sameNumber(nan[0],0.f)) {
        std::fputs("AI fixture NaN comparison failed\n",stderr);return 1;
    }
    std::feclearexcept(FE_ALL_EXCEPT);
#if !defined(__x86_64__)
    return 77;
#else
    unsigned failed=0;
    for (unsigned block=0;block<26;++block) {
        const pid_t child=fork();
        if (child<0) { std::perror("AI tick arithmetic fork");++failed;continue; }
        if (!child) { run(block);std::_Exit(0); }
        int status=0;pid_t waited;
        do { waited=waitpid(child,&status,0); } while (waited<0&&errno==EINTR);
        if (waited!=child || !WIFEXITED(status) || WEXITSTATUS(status)) ++failed;
    }
    if (failed) return 1;
    std::puts("AI tick arithmetic: all independent blocks passed");
#endif
}
