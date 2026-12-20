// [TEMP] [CHOSEN, not recovered] Numeric subsets of six dedicated ELF bodies, without services.
#include "../BF2/Game/Objects/Game/AntennaArithmetic.h"
#include "../BF2/Game/Objects/Game/UAVVehicleMath.h"
#include "../BF2/Animation/BoneAnimation/RagDollTemplateArithmetic.h"
#include "../BF2/Game/Objects/Game/ArtilleryArithmetic.h"
#include "../BF2/Game/Objects/Game/CommanderArithmetic.h"
#include "../BF2/Game/Objects/Base/CameraShakeArithmetic.h"
#include <cstdio>
#include <cstring>
#include <limits>
#include <initializer_list>
#if DEDICATED && !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
namespace {
using namespace dice::hfe;
using namespace dice::hfe::world;
unsigned checks,failures;
std::uint32_t bits(float f) { std::uint32_t b;std::memcpy(&b,&f,4);return b; }
void check(bool ok,const char* address) { ++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",address);} }
long double binary80(bf2x87::transcendental::Ext x)
{ long double r=0;std::memcpy(&r,&x.sig,8);std::memcpy(reinterpret_cast<unsigned char*>(&r)+8,&x.se,2);return r; }
long double root(long double x) { long double r;__asm__ volatile("fsqrt":"=t"(r):"0"(x));return r; }
long double cosine(float x) { long double r;__asm__ volatile("fcos":"=t"(r):"0"((long double)x));return r; }
long double arcsine(float x) {
    volatile long double square=(long double)x*x,remaining=1.0L-square;
    long double q=root(remaining),r;
    __asm__ volatile("fpatan":"=t"(r):"0"(q),"u"((long double)x):"st(1)");return r;
}
}
int main(){
    std::fesetround(FE_TONEAREST);
    using namespace bf2x87;
    using namespace library_site_arithmetic;
    // 0817AB5D..0817ABFD: the distance and proximity predicate have different operands.
    for(float f:{.1f,1.0f,1000.0f,16777216.0f}){
        Vec3 a{f,4,3},b{.0001f,0,0};auto value=entryDistance(a,b);
        volatile long double x=(long double)a.x-b.x,y=(long double)a.y-b.y,z=(long double)a.z-b.z;
        volatile long double square=y*y+x*x;square=square+z*z;
        check(bits(value.distance)==bits((float)root(square)),"0817AB97 entry root store");
    }
    for(float x:{-.875f,-.1f,0.0f,.1f,.875f})for(float z:{-1.0f,1.0f}){
        const Vec3 v{x,0,z};
        volatile long double yaw=arcsine(x)*57.2957763671875L;
        if(z<0)yaw=180.0L-yaw;
        check(bits(store(ropeYaw(v)))==bits((float)yaw),"0817B3EE..0817B40E attach yaw");
        volatile long double facing=yaw;if(facing<0)facing=facing+360;
        volatile long double score=std::fabs(facing-42.0L)/100.0L;score=score+3.0L;
        check(bits(store(entryScore(ropeYaw(v),42,3)))==bits((float)score),"0817AEC2..0817AF25 entry yaw and score");
        volatile long double rate=arcsine(x)*57.2957763671875L;rate=rate/(long double)uavmath::kTurnRateDivisor;
        check(bits(uavmath::turnRateELF(x))==bits((float)rate),"081CD531..081CD551 UAV return retained");
    }
    std::feclearexcept(FE_ALL_EXCEPT);
    check(std::isnan(uavArgument(std::numeric_limits<float>::quiet_NaN(),1))&&!(std::fetestexcept(FE_INVALID)),
          "081CD519..081CD529 unordered UAV clamp is quiet");
    float savedRadius;const auto radius=uavRadius(16777216.0f,savedRadius);
    volatile long double expanded=16777216.0L+5.0L;
    check(bits(store(mul(radius,radius)))==bits((float)(expanded*expanded)),"081CD55C..081CD56A live expanded radius square");
    const auto sample=uavSample({1,2,3},5,25,2,1,-1,1);
    check(bits(sample.x)==bits((float)(1.0L-root(26.0L)))&&sample.y==2&&sample.z==5.5f,"081CD5F0..081CD633 UAV sample stores");
    std::feclearexcept(FE_ALL_EXCEPT);
    check(uavHeight(1,wide(0.999999999068677425384521484375))==1&&!(std::fetestexcept(FE_INEXACT)),
          "081CD647..081CD657 losing live height is not stored");
    const float nan=std::numeric_limits<float>::quiet_NaN();
    std::feclearexcept(FE_ALL_EXCEPT);
    check(uavHeight(7,wide(nan))==7&&!(std::fetestexcept(FE_INVALID)),"081CD5A3 unordered water keeps terrain");
    check(std::isnan(uavHeight(nan,wide(8)))&&!(std::fetestexcept(FE_INVALID)),"081CD647 unordered maximum retained");
    for(bool dihedral:{false,true})for(float angle:{-135.0f,-45.0f,0.0f,10.0f,90.0f}){
        float last,radians;
        auto terms=dice::anim::ragdoll_constraint_arithmetic::prepare(2,wide(3),angle,dihedral,last,radians);
        volatile long double rad=(long double)(dihedral?angle:std::fabs(angle))*(long double).017453292f;
        const float argument=(float)rad;
        volatile long double sq=13.0L-cosine(argument)*12.0L;
        const float expected=(float)root(sq);
        check(bits(store(dice::anim::ragdoll_constraint_arithmetic::distance(terms,libCosf(radians))))==bits(expected),
              dihedral?"08340CE3..08340D04 dihedral cosine product":"08340AF3..08340B16 angular cosine product");
    }
    Vec3 velocity;
    const auto acceleration=antenna_arithmetic::motion({3,4,5},{1,2,3},{1,1,1},.5f,velocity);
    check(velocity.x==4&&acceleration.x==3&&acceleration.y==3&&acceleration.z==3,"08168E00..08168E75 antenna motion");
    float v=1,angle=2;
    antenna_arithmetic::spring(v,angle,wide(3),wide(4),.5f,.25f,.125f,.25f,10,.5f,false);
    volatile long double live=1.0L-(4.0L*.25L+3.0L*.5L);live=live-.125L*2.0L;live=live-.25L*live;
    const float expectedV=(float)live;const float expectedAngle=(float)((long double).5f*expectedV+2.0L);
    check(bits(v)==bits(expectedV)&&bits(angle)==bits(expectedAngle),"08168F73..0816906C antenna spring stores");
    float heading=270;
    check(antenna_arithmetic::heading(heading,wide(10),wide(3),.1f)==325&&heading==322,"0816939E..081694E5 antenna heading");
    check(antenna_arithmetic::target(0,0)==wide(0),"08169148..08169176 antenna resting target");
    std::feclearexcept(FE_ALL_EXCEPT);
    check(antenna_arithmetic::target(nan,0)==wide(0)&&!(std::fetestexcept(FE_INVALID)),
          "08169160..08169176 unordered antenna rest test is quiet");
    // 0816D490..0816D518: calcParabellicXDistance, from the listing. The flight term stays
    // wide through the discriminant; only the negated half reads its float copy.
    for(float g:{9.81f,20.0f})for(float v:{50.0f,173.5f,300.0f})for(float h:{-50.0f,-3.25f,0.0f,12.5f,50.0f})
    for(float a:{.3f,.78539819f,1.1f}){
        const long double s=binary80(libraryResult(transcendental::Op::ScalarSin,a));
        const long double c=binary80(libraryResult(transcendental::Op::ScalarCos,a));
        volatile long double hc=(long double)h*-2.0L;hc=hc/(long double)g;
        volatile long double v2=(long double)v+(long double)v;
        volatile long double flight=s*v2;flight=flight/(long double)g;
        const float stored=(float)flight;
        const float negativeHalf=(float)((long double)(-stored)*.5L);
        volatile long double p=.5L*flight;volatile long double sq=p*p;volatile long double d=sq-hc;
        // 0816D4F2 FSQRT keeps its binary80 result through 0816D4FC;
        // 0816D502 is the next float store. The software carrier has the same width.
        long double r=root(d);if(r!=r)r=::sqrtf((float)d);
        volatile long double sum=r+(long double)negativeHalf;const float t=(float)sum;
        volatile long double expected=c*(long double)v;expected=expected*(long double)t;
        const Real actual=artillery_arithmetic::parabolicDistance(g,v,h,libSinf(a),libCosf(a));
        const bool equal=(actual==wide(expected)||(actual!=actual&&expected!=expected))&&
                         bits(store(actual))==bits((float)expected);
        if(!equal)std::fprintf(stderr,"parabolic g=%a v=%a h=%a a=%a discriminant=%La root=%La time=%a actual=%a expected=%a\n",
            g,v,h,a,(long double)d,r,t,store(actual),(float)expected);
        check(equal,"0816D4A3..0816D510 live parabolic distance");
    }
    // 0816D611..0816D662: the horizontal distance from wide differences and squares.
    for(float x:{.1f,3.0f,1234.5f,16777217.0f})for(float z:{-.7f,0.0f,98765.4f}){
        const Vec3 from{.25f,1,-1.5f},to{x,7,z};
        volatile long double dx=(long double)to.x-(long double)from.x,dz=(long double)to.z-(long double)from.z;
        volatile long double sq=dz*dz;sq=sq+dx*dx;
        check(bits(artillery_arithmetic::horizontalDistance(from,to))==bits((float)root(sq)),"0816D611..0816D662 horizontal distance");
    }
    // 080C797C..080C798E: the drop angle is one extended quotient-product chain, stored as double.
    unsigned differing=0;
    for(int degrees=0;degrees<360;++degrees){
        volatile long double angle=(long double)degrees/(long double)360.0f;angle=angle*(long double)6.28;
        const double expected=(double)angle,actual=commander_arithmetic::dropAngle(degrees);
        check(std::memcmp(&expected,&actual,8)==0,"080C797C..080C798E drop angle");
        differing+=static_cast<double>(degrees)/360.0*6.28!=expected;
    }
    check(differing>0,"080C797C binary64 evaluation differs for some drop angles");
    // 081DC321..081DC366: the explosion shake keeps the remaining time, progress and its
    // complement wide; amplitude and argument are the stores.
    unsigned shakeDiffers=0;
    for(float remaining:{.6f,.41f,.1234567f,.016f})for(float dt:{.01666667f,.033f,.05f})for(float magnitude:{.25f,1.0f,.7f}){
        volatile long double left=(long double)remaining-(long double)dt;
        volatile long double ratio=left/(long double).6f;volatile long double progress=1.0L-ratio;
        volatile long double scale=(long double)2.0f*(long double)magnitude;
        volatile long double complement=1.0L-progress;volatile long double amplitude=complement*scale;
        volatile long double argument=progress*(long double)6.2831855f;argument=argument*(long double)7.0f;
        const auto shake=camera_shake_arithmetic::explosionShake(remaining,dt,.6f,2.0f,magnitude,6.2831855f,7.0f);
        check(bits(shake.remaining)==bits((float)left)&&bits(shake.amplitude)==bits((float)amplitude)
              &&bits(shake.argument)==bits((float)argument),"081DC321..081DC366 explosion shake");
        const float fl=remaining-dt,fp=1.0f-fl/.6f,fa=(1.0f-fp)*(2.0f*magnitude),fg=fp*6.2831855f*7.0f;
        shakeDiffers+=bits(fa)!=bits(shake.amplitude)||bits(fg)!=bits(shake.argument);
    }
    check(shakeDiffers>0,"081DC321 binary32 locals differ for some explosion shakes");
    std::printf("library site arithmetic: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
#else
int main(){return 77;}
#endif
