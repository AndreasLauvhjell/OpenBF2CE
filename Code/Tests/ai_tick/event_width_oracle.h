// [TEMP] [CHOSEN, not recovered] Event arithmetic transcribed from the original ELF.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/DecisionArithmetic.h"
#include "position_time_cases.h"

// ELF 001B1C86..001B1CF0, including the non-popping component copies.
static long double eventDistanceInstructions(const Vec3& a,const Vec3& b)
{
    float scratch[9]={}; long double result;
    __asm__ volatile(
        ".intel_syntax noprefix\n"
        "fld dword ptr [rdi]; fld dword ptr [rdi+4]; fld dword ptr [rdi+8]\n"
        "fxch st(2); fst dword ptr [rdx]; fxch st(1); fst dword ptr [rdx+4]\n"
        "fxch st(2); fst dword ptr [rdx+8]\n"
        "fld dword ptr [rsi]; fld dword ptr [rsi+4]; fld dword ptr [rsi+8]\n"
        "fxch st(2); fst dword ptr [rdx+12]; fsubrp st(4),st\n"
        "fst dword ptr [rdx+16]; fsubrp st(4),st\n"
        "fst dword ptr [rdx+20]; fsubrp st(1),st\n"
        "fxch st(1); fst dword ptr [rdx+24]; fmul st,st(0)\n"
        "fxch st(2); fst dword ptr [rdx+28]; fmul st,st(0)\n"
        "fxch st(1); fst dword ptr [rdx+32]; fmul st,st(0)\n"
        "fxch st(2); faddp st(1),st; faddp st(1),st\n"
        "fstp tbyte ptr [rcx]\n.att_syntax prefix\n"
        : : "D"(&a),"S"(&b),"d"(scratch),"c"(&result) : "memory","st","st(1)","st(2)","st(3)","st(4)","st(5)");
    return result;
}

// ELF 001AB986..001AB9DE. ST2 consumes the unrounded spread, the other axes reload.
static Vec3 formationInstructions(Vec3 offset,Vec3 reference,float ownProduct,float other)
{
    const float three=3; float copy; Vec3 result;
    __asm__ volatile(
        "flds %[other]; fmuls %[three]; fadds %[own]; fsts %[copy]; flds %[copy]; flds %[copy]; "
        "fxch %%st(2); fmuls %[x]; fxch %%st(1); fmuls %[y]; fxch %%st(2); fmuls %[z]; "
        "fxch %%st(1); fsts %[copy]; fxch %%st(2); fsts %[copy]; fxch %%st(1); fsts %[copy]; "
        "fxch %%st(2); fadds %[rx]; fxch %%st(1); fadds %[ry]; fxch %%st(2); fadds %[rz]; "
        "fxch %%st(1); fsts %[copy]; fxch %%st(2); fsts %[copy]; fxch %%st(1); fsts %[copy]; "
        "fxch %%st(2); fstps %[outx]; fstps %[outy]; fstps %[outz]"
        : [outx] "=m"(result.x),[copy] "=m"(copy),[outy] "=m"(result.y),[outz] "=m"(result.z)
        : [own] "m"(ownProduct),[other] "m"(other),[three] "m"(three),[x] "m"(offset.x),[y] "m"(offset.y),[z] "m"(offset.z),
          [rx] "m"(reference.x),[ry] "m"(reference.y),[rz] "m"(reference.z) : "st","st(1)","st(2)");
    return result;
}

static void eventWidthCases()
{
    positionTimeCases();
    namespace e=dice::hfe::ai::event_arithmetic;
    unsigned wideDistances=0, spreadsDiffer=0,radioDistances=0;
    for(int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for(unsigned i=0;i<4096;++i) {
            const float k=static_cast<float>(i+1)/13;
            Vec3 a={k,.03f,-.71f}, b={-.37f,k/7,.11f};
            const long double distance=eventDistanceInstructions(a,b);
            equal("001AA130/001B1CF2 live squared distance",e::distanceSquared(b,a),distance);
            wideDistances+=distance!=static_cast<float>(distance);
            const Vec2 position={a.x,a.z},centre={b.x,b.z};
            long double horizontal;float scratch;
            // ELF 003E5940..003E5968: both differences survive their scratch copies.
            __asm__ volatile("flds %2; fsubrs %3; fsts %1; flds %4; fsubrs %5; fsts %1; "
                "fxch; fsts %1; fmul %%st(0); fxch; fsts %1; fmul %%st(0); faddp; fstpt %0"
                :"=m"(horizontal),"=m"(scratch):"m"(centre.x),"m"(position.x),"m"(centre.y),"m"(position.y):"st","st(1)");
            equal("003E5974 horizontal radio range",e::messageDistanceSquared(position,centre),horizontal);
            radioDistances+=horizontal!=static_cast<float>(horizontal);
            const Vec3 offset={.8f,0,-.6f}, reference={.3f,0,.7f};
            const float own=.13f;
            const Vec3 wanted=formationInstructions(offset,reference,own,k);
            const Vec3 got=e::formationOffset(offset,reference,own,k);
            equal("001AB9D8/001ABBB8/001ABDA8 X",got.x,wanted.x);
            equal("formation Y",got.y,wanted.y); equal("formation Z",got.z,wanted.z);
            const float narrow=(k*3+own)*offset.x+reference.x;
            spreadsDiffer+=wanted.x!=narrow;
            float target;
            __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
                :"=m"(target):"m"(k),"m"(a.x),"m"(a.z):"st");
            equal("001D77F3 projected target",e::projectedTarget(k,a.x,a.z),target);
            const double now=static_cast<double>(k)/13, before=-.1;
            double deadline; const float period=.03f;
            __asm__ volatile("fldl %1; fadds %2; fstpl %0"
                :"=m"(deadline):"m"(now),"m"(period):"st");
            equal("001C4325 message deadline",e::messageTime(now,period),deadline);
            long double age;
            __asm__ volatile("fldl %1; fsubl %2; fstpt %0": "=m"(age):"m"(now),"m"(before):"st");
            unsigned char flare;
            const double delay=1;
            // ELF 001E30DC..001E30E3: live subtraction, compare, fall-through iff CF is clear.
            __asm__ volatile("fldl %3; fldl %1; fsubl %2; fucomip %%st(1); "
                "fstp %%st(0); setae %0"
                :"=qm"(flare):"m"(now),"m"(before),"m"(delay):"cc","st","st(1)");
            equal("001E30DF flare delay",e::flareReady(now,before,delay),flare!=0);
            equal("003E599C radio age",e::messageExpired(now,before),age>60);
        }
    }
    std::fesetround(FE_TONEAREST);
    for(float period:{10.0f,60.0f}) {
        const int exponent=period==60 ? -48 : -50;
        volatile double now=std::ldexp(1.0,exponent)+std::ldexp(1.0,exponent-13);
        double expected;
        // ELF 00326D2E / 00326D36: FADD binary32, then FST(P) binary64.
        __asm__ volatile("fldl %1; fadds %2; fstpl %0":"=m"(expected):"m"(now),"m"(period):"st");
        equal("00326D3E..00326D47 commander deadlines",e::messageTime(now,period),expected);
        volatile double narrow=now+static_cast<double>(period);
        equal("commander deadline discriminates binary64 addition",expected!=narrow,true);
    }
    volatile double formationNow=std::ldexp(1.0,-56)+std::ldexp(1.0,-69);const double interval=.2;
    double formationTime;
    __asm__ volatile("fldl %1; faddl %2; fstpl %0":"=m"(formationTime):"m"(formationNow),"m"(interval):"st");
    equal("001AA167 formation deadline",bf2x87::storeDouble(e::formationDeadline(formationNow)),formationTime);
    volatile double narrowFormation=formationNow+interval;
    equal("formation deadline discriminates binary64 addition",formationTime!=narrowFormation,true);
    equal("live distance discriminates binary32",wideDistances>0,true);
    equal("live formation X discriminates binary32",spreadsDiffer>0,true);
    equal("live radio distance discriminates binary32",radioDistances>0,true);
    volatile double twenty=20,one=1;
    equal("003E53F6 pickup interval retains double difference",
        dice::hfe::ai::decision_arithmetic::elapsedLess(twenty,std::ldexp(1.0,-55),20),true);
    equal("001E30DF flare interval retains double difference",
        e::flareReady(one,std::ldexp(1.0,-55),1),false);
    const double nan=std::numeric_limits<double>::quiet_NaN();
    for (double time:{0.0,.1,1.0,2.0,nan}) for (double previous:{0.0,.1,nan}) {
        unsigned char expected;
        const double delay=1;
        __asm__ volatile("fldl %3; fldl %1; fsubl %2; fucomip %%st(1); "
            "fstp %%st(0); setae %0"
            :"=qm"(expected):"m"(time),"m"(previous),"m"(delay):"cc","st","st(1)");
        equal("001E30E3 flare comparison",e::flareReady(time,previous,delay),expected!=0);
    }
    equal("001E30E3 unordered flare refuses",e::flareReady(nan,0,1),false);
    // ELF 001F8D73..001F8DD6: X/Y compare live differences; Z compares a float copy.
    const float epsilon=1.1920928955078125e-7f;
    for (unsigned lane=0;lane<3;++lane) {
        Vec3 cached={0,0,0},position={0,0,0};
        if (lane==0) { cached.x=epsilon;position.x=-0x1p-50f; }
        if (lane==1) { cached.y=epsilon;position.y=-0x1p-50f; }
        if (lane==2) { cached.z=epsilon;position.z=-0x1p-50f; }
        float left=epsilon,right=-0x1p-50f,stored;
        unsigned char expected;
        if (lane<2) {
            __asm__ volatile("flds %2; fsubs %3; fabs; flds %1; fucomip %%st(1); "
                "fstp %%st(0); setae %0":"=qm"(expected):"m"(epsilon),"m"(left),"m"(right):"cc","st","st(1)");
        } else {
            __asm__ volatile("flds %3; fsubs %4; fstps %1; flds %1; fabs; flds %2; "
                "fucomip %%st(1); fstp %%st(0); setae %0"
                :"=qm"(expected),"=m"(stored):"m"(epsilon),"m"(left),"m"(right):"cc","st","st(1)");
        }
        equal("001F8D87/001F8D9E/001F8DD2 ground cache",e::samePosition(cached,position),expected!=0);
        equal("ground cache spill distinguishes X/Y from Z",expected!=0,lane==2);
    }
    equal("001F8D8B unordered ground query misses",e::samePosition({0,0,0},{static_cast<float>(nan),0,0}),false);
    equal("003E599C unordered radio age refuses",e::messageExpired(nan,0),false);
    for(float value:{.37f,-.37f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),2147483648.0f}) {
        int integer;
        __asm__ volatile("cvttss2si %1,%0":"=r"(integer):"m"(value));
        equal("0034DF92/0034E012 integer indefinite",bf2x87::toIntTruncate(value),integer);
    }
}
