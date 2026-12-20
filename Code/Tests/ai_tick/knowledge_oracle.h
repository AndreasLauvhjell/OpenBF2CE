// [TEMP] [CHOSEN, not recovered] Curve and knowledge expressions from original instructions.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/SCurve.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/CurveArithmetic.h"

#include "curve_instructions.h"

// ELF 002EFECE..002EFED4 / 002F0353..002F035C / 002F0950..002F0956,
// and the two weighted additions at 002F181E..002F184A.
static float curveTermInstructions(long double curve, float scale, float bias)
{
    float result;
    __asm__ volatile("fldt %1; fmuls %2; fadds %3; fstps %0"
        : "=m"(result) : "m"(curve), "m"(scale), "m"(bias) : "st");
    return result;
}

// ELF 002DBA20..002DBA2D.
static bool informationUpdateInstructions(double now, double previous, float interval)
{
    unsigned char result;
    __asm__ volatile("fldl %2; fadds %3; fldl %1; fucomip %%st(1); fstp %%st(0); seta %0"
        : "=qm"(result) : "m"(now), "m"(previous), "m"(interval) : "cc", "st", "st(1)");
    return result;
}

// ELF 0021EEE9..0021EF64: live differences, (y*y+x*x)+z*z, FSQRT,
// FUCOMI/FCMOVBE against ten, multiplication by binary32 0.1, one FSTP.
static float coverArgumentInstructions(const Vec3& threat,const Vec3& position)
{
    volatile float minimum=10,scale=.1f;
    float result;
    __asm__ volatile("flds 4(%1); fsubs 4(%2); fmul %%st(0); "
        "flds 0(%1); fsubs 0(%2); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; fsqrt; "
        "flds %3; fxch; fucomi %%st(1); fcmovbe %%st(1),%%st; "
        "fstp %%st(1); fmuls %4; fstps %0"
        :"=m"(result):"r"(&threat),"r"(&position),"m"(minimum),"m"(scale)
        :"memory","cc","st","st(1)");
    return result;
}

static void knowledgeCases()
{
    using dice::hfe::ai::SCurve;
    namespace curve=dice::hfe::ai::curve_arithmetic;
    namespace event=dice::hfe::ai::event_arithmetic;
    std::fesetround(FE_TONEAREST);
    unsigned coverDifferent=0;
    volatile float coordinates[]={.13f,.37f,.91f,10.000001f,13.37f,-29.59f,
        std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()};
    for (unsigned i=0;i<512;++i) {
        const Vec3 threat={coordinates[i%8],coordinates[(i/8)%8],coordinates[(i/64)%8]};
        const Vec3 position={coordinates[0],coordinates[1],coordinates[2]};
        const float expected=coverArgumentInstructions(threat,position);
        equal("0021EF64 cover argument",curve::coverArgument(threat,position),expected);
        volatile float x=threat.x-position.x,y=threat.y-position.y,z=threat.z-position.z;
        volatile float xx=x*x,yy=y*y,zz=z*z,xy=xx+yy,square=xy+zz;
        volatile float distance=std::sqrt(square),clamped=distance>10.f ? distance : 10.f;
        volatile float early=clamped*.1f;
        if (std::isfinite(expected)&&expected!=early) ++coverDifferent;
    }
    equal("0021EF64 corpus distinguishes early distance stores",coverDifferent>0,true);
    // One extra cell admits the original index conversion at an upward-rounded endpoint.
    // This fixture table deliberately models only interpolation, not SCurve::init's constants.
    float table[102];
    for (unsigned i=0;i<102;++i) table[i]=static_cast<float>(i*i+3)/10003.0f;
    float* const previous=SCurve::curveValues;
    SCurve::curveValues=table;
    unsigned liveDiffers=0, physicalDiffers=0, unitDiffers=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        const float nan=std::numeric_limits<float>::quiet_NaN();
        for (unsigned i=0;i<8192;++i) {
            float x=static_cast<float>(i)/8192.0f;
            if (i==0) x=nan;
            if (i==1) x=-1;
            if (i==2) x=1;
            const long double expected=curveInstructions(x,table);
            const auto actual=SCurve::calculateExtended(x);
            equal("0036F5A5 live interpolation",actual,expected);
            equal("0036F5A5 float interface",SCurve::calculate(x),static_cast<float>(expected));
            const float one=1,two=2,scoreStrength=.37f,slope=.13f,scale=.91f,offset=.19f,base=13.37f,enemy=.29f,temperature=.59f,distance=7.13f;
            float complement,covered,cover,resource,defense;long double ammoScore;
            __asm__ volatile("fldt %1; fsubrs %2; fstps %0":"=m"(complement):"m"(expected),"m"(one):"st");
            equal("001FFE34..001FFE3A curve complement",curve::complement(actual),complement);
            __asm__ volatile("fldt %1; fsubrs %2; fmuls %3; fstps %0"
                :"=m"(covered):"m"(expected),"m"(one),"m"(scoreStrength):"st");
            equal("002235F8..00223604 covered strength",curve::coveredStrength(actual,scoreStrength),covered);
            __asm__ volatile("fldt %1; fmuls %2; flds %3; fdivp; fstpt %0"
                :"=m"(ammoScore):"m"(expected),"m"(distance),"m"(scoreStrength):"st","st(1)");
            equal("00218D39..00218D4C live ammo score",curve::ammoScore(actual,scoreStrength,distance),ammoScore);
            __asm__ volatile("fldt %1; fmuls %2; fsubs %3; fmuls %4; fmuls %5; fstps %0"
                :"=m"(cover):"m"(expected),"m"(slope),"m"(offset),"m"(one),"m"(scale):"st");
            equal("0021EFA8..0021EFC3 cover urgency",curve::coverUrgency(actual,slope,scale),cover);
            __asm__ volatile("fldt %1; fsubrs %2; fmuls %3; fstps %0"
                :"=m"(resource):"m"(expected),"m"(two),"m"(base):"st");
            equal("00338721..00338738 resource need",curve::resourceNeed(actual,base),resource);
            __asm__ volatile("fldt %1; fsubrs %2; flds %3; fadds %4; fmulp; fstps %0"
                :"=m"(defense):"m"(expected),"m"(two),"m"(enemy),"m"(temperature):"st","st(1)");
            equal("00338C6E..00338C8B defense need",curve::defenseNeed(actual,enemy,temperature),defense);
            liveDiffers += expected != static_cast<float>(expected);
            const float physical=curveTermInstructions(expected,.5f,.5f);
            equal("002EFED4/002F035C/002F0956",curve::physicalModifier(actual,.5f),physical);
            const float earlyPhysical=curveTermInstructions(static_cast<float>(expected),.5f,.5f);
            physicalDiffers += physical != earlyPhysical;
            const float ammo=curveTermInstructions(expected,.5f,.25f);
            equal("002F182D",curve::ammoTerm(actual),ammo);
            const long double health=curveInstructions(1-x,table);
            const float strength=curveTermInstructions(health,.25f,ammo);
            equal("002F183E/002F184A",curve::unitModifier(SCurve::calculateExtended(1-x),ammo),strength);
            unitDiffers += strength != curveTermInstructions(static_cast<float>(health),.25f,ammo);
        }
        const double timeCases[]={.1,9007199254740992.0,std::numeric_limits<double>::quiet_NaN()};
        for (double now:timeCases) for (double before:timeCases) for (float interval:{-.5f,0.0f,.03f})
            equal("002DBA29..002DBA2D",event::informationUpdateRequired(now,before,interval),
                informationUpdateInstructions(now,before,interval));
    }
    equal("0036F5A5 live result differs from binary32",liveDiffers>0,true);
    equal("002EFED4 early curve store differs",physicalDiffers>0,true);
    equal("002F184A early curve store differs",unitDiffers>0,true);
    std::fesetround(FE_TONEAREST);
    volatile double now=9007199254740992.0;
    equal("002DBA29 live deadline differs from binary64 sum",
        event::informationUpdateRequired(now,9007199254740992.0,-.5f),true);
    SCurve::curveValues=previous;
}
