// [TEMP] [CHOSEN, not recovered] Memory-only animation sampling over owned channels.
#include "../BF2/Animation/BoneAnimation/BoneAnimation.h"
#include "../BF2/Math/Quat.h"
#include "../BF2/Math/Vec3.h"
#include <cstdio>
#include <cmath>
#include <cfenv>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#if !defined(_MSC_VER)
#include <unistd.h>
#include <sys/wait.h>
#endif
#if DEDICATED && !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
namespace {
using namespace dice::hfe;
unsigned checks,failures;
void check(bool condition,const char* text){++checks;if(!condition){++failures;std::fprintf(stderr,"FAIL %s\n",text);}}
unsigned bits(float value){unsigned result;std::memcpy(&result,&value,4);return result;}
void equal(float a,float b,const char* text){check(bits(a)==bits(b)||(std::isnan(a)&&std::isnan(b)),text);}
struct Samples : dice::anim::BoneAnimation {
    Samples()
    {
        // Only the state needed by the two-frame sampling path is modelled.
        m_boneCount=1;m_boneIds=new unsigned short[1]{0};
        m_boneIdToIndex=new unsigned short[2]{0,0xffff};m_maxBoneId=1;m_minBoneId=0;
        m_invLength=1;looping=false;m_compressed.frameCount=2;m_compressed.boneCount=1;
        m_compressed.precisionBits=15;m_compressed.boneData=new dice::anim::BoneData[1]{};
        auto& bone=m_compressed.boneData[0];bone.samples=new unsigned short[21];
        for(unsigned channel=0;channel<7;++channel)
        {
            bone.samples[3*channel]=0x0302;
            const int first=channel==3?32767:(channel<3?0:1000*int(channel-3));
            const int second=channel==3?32767:-first;
            bone.samples[3*channel+1]=static_cast<unsigned short>(first);
            bone.samples[3*channel+2]=static_cast<unsigned short>(second);
            if(channel<6)bone.channelEnd[channel]=static_cast<unsigned short>(3*(channel+1));
        }
        m_loaded=true;
    }
};
Vec3 expectedPosition(int first,int second,float fraction)
{
    float out[3];
    for(int lane=0;lane<3;++lane)
    {
        // 0833ECD5/0833ECFF -> 0833EC11, then 08339373..083393BA.
        volatile long double scale=1.0L/32767.0L;
        volatile long double aProduct=scale*(first==0?1000*(lane+1):-1000*(lane+1));
        volatile long double bProduct=scale*(second==0?1000*(lane+1):-1000*(lane+1));
        volatile float a=(float)aProduct,b=(float)bProduct;
        volatile long double difference=(long double)b-a,product=difference*fraction,sum=product+a;
        out[lane]=(float)sum;
    }
    return Vec3{out[0],out[1],out[2]};
}
void sampling()
{
    Samples animation;
    for(int rounding:{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO})for(bool loops:{false,true})
      for(float time:{0.0f,.13f,.73f,1.01f,-.00000001f})
    {
        std::fesetround(rounding);animation.looping=loops;animation.m_lastTime=-100;
        int first=-1,second=-1;float fraction=0;
        if(!loops){if(time>=1){first=0;second=1;fraction=1;}else if(time<=0){first=0;second=1;}}
        if(first==-1)
        {
            float integral;volatile long double remainder=::modff(time,&integral);
            if(remainder<0)remainder=remainder+1.0L;
            volatile float scaled=(float)(remainder*(loops?2.0L:1.0L));
            fraction=::modff(scaled,&integral);first=int(integral);if(first>=2)first=0;
            second=first+1;if(second>=2)second=0;
        }
        const Vec3 expected=expectedPosition(first,second,fraction);
        Quat rotation={3,4,5,6};Vec3 position={7,8,9};
        animation.getValue(0,time,rotation,position,0);
        check(animation.m_frameA==first && animation.m_frameB==second,"0833987D cached frame indices");
        equal(animation.m_frameFraction,fraction,"0833987A cached frame fraction");
        equal(position.x,expected.x,"083396D2 sampled X");equal(position.y,expected.y,"083396D4 sampled Y");equal(position.z,expected.z,"083396D7 sampled Z");
        check(animation.getBonePose(0,time,rotation,position),"083393BD pose reports mapped bone");
        equal(position.x,expected.x,"083393B3 pose X");equal(position.y,expected.y,"083393B7 pose Y");equal(position.z,expected.z,"083393BA pose Z");
    }
}
void refusal()
{
    dice::anim::BoneAnimation unloaded;Quat rotation={3,4,5,6};Vec3 position={7,8,9};
    unloaded.getValue(0,.13f,rotation,position,1);
    check(rotation.w==6 && position.x==7,"08339494 unloaded sample leaves outputs");
    check(!unloaded.getBonePose(0,.13f,rotation,position),"083391E1 unloaded pose refuses");
    Samples animation;animation.getValue(1,.13f,rotation,position,1);
    check(rotation.x==0 && rotation.y==0 && rotation.z==0 && rotation.w==1,"08339819 absent sample rotation identity");
    check(position.x==0 && position.y==0 && position.z==0,"0833982F absent sample translation zero");
    rotation={3,4,5,6};position={7,8,9};
    check(!animation.getBonePose(1,.13f,rotation,position),"08339275 absent pose refuses");
    check(rotation.w==6 && position.x==7,"08339256 absent pose leaves outputs");
}
void jitter()
{
    Samples animation;animation.m_jitterChance=10;animation.m_jitterAmplitude=1.17f;
    std::srand(42);const int chance=std::rand(),x=std::rand(),y=std::rand(),next=std::rand();
    (void)chance;std::srand(42);
    Quat rotation;Vec3 position;animation.getValue(0,.13f,rotation,position,.1234567f);
    Vec3 expected=expectedPosition(0,1,.13f);
    // 08339737/08339789 store each amplitude before its own rand call.
    volatile long double amplitudeProduct=(long double).1234567f*1.17f;
    volatile float amplitude=(float)amplitudeProduct;
    volatile long double xProduct=(long double)amplitude*float(x%256-128);
    volatile long double xOffset=xProduct*0x1p-8L,xSum=xOffset+expected.x;
    volatile long double yProduct=(long double)float(y%256-128)*amplitude;
    volatile long double yOffset=0x1p-8L*yProduct,ySum=yOffset+expected.y;
    equal(position.x,(float)xSum,"08339781 root jitter X");equal(position.y,(float)ySum,"083397D1 root jitter Y");
    equal(position.z,expected.z,"root jitter leaves Z");
    check(std::rand()==next,"083396FB/0833973D/0833978C exactly three host-CRT draws");
}
}
int main()
{
    unsigned failed=0;
    for(auto block:{sampling,refusal,jitter})
    {
        const pid_t child=fork();if(child<0)return 2;
        if(!child){std::fesetround(FE_TONEAREST);block();std::printf("animation sampling: %u checks, %u failures\n",checks,failures);std::fflush(stdout);_exit(failures?1:0);}
        int status=0;if(waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status))++failed;
    }
    return failed?1:0;
}
#else
int main(){return 77;}
#endif
