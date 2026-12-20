// [TEMP] [CHOSEN, not recovered] Independent instruction cases for movement stores.
#pragma once

static float tankFrontInstructions(float front,float radius,float length)
{
    // ELF 002D3610..002D3651: FSTP numerator, live denominator, FDIV, FSTP.
    float numerator,result;
    __asm__ volatile("flds %2; fsubs %3; fstps %0; flds %4; fsubs %3; "
                     "flds %0; fdiv %%st(1),%%st; fstps %1; fstp %%st(0)"
        :"=m"(numerator),"=m"(result):"m"(front),"m"(radius),"m"(length):"st","st(1)");
    return result;
}

static float tankSpeedInstructions(float ratio,long double maximum)
{
    // ELF 002D36C5..002D36FD: duplicated getter, one float copy and live half.
    const float half=.5f,one=1;float saved,result;
    __asm__ volatile("fldt %2; fld %%st(0); fstps %0; fmuls %3; "
                     "flds %4; fxch; fsubrs %0; fxch; fsubrs %5; fmulp; "
                     "fsubrs %0; fstps %1"
        :"=m"(saved),"=m"(result):"m"(maximum),"m"(half),"m"(ratio),"m"(one):"st","st(1)");
    return result;
}

static Vec2 tankDirectionInstructions(const Vec2& point,const Vec2& position)
{
    // ELF 002C4D90..002C4E0D, finite length above 1e-6: the FST copies
    // do not round the operands subsequently squared by FMUL ST,ST.
    Vec2 copy,result;long double inverse;
    __asm__ volatile("flds %3; fsubs %4; fsts %0; fmul %%st(0); "
                     "flds %5; fsubs %6; fsts %1; fmul %%st(0); faddp; "
                     "fsqrt; fld1; fdivp; fstpt %2"
        :"=m"(copy.x),"=m"(copy.y),"=m"(inverse)
        :"m"(point.x),"m"(position.x),"m"(point.y),"m"(position.y):"st","st(1)");
    __asm__ volatile("fldt %2; flds %3; fmul %%st(1); fstps %0; fmuls %4; fstps %1"
        :"=m"(result.x),"=m"(result.y):"m"(inverse),"m"(copy.x),"m"(copy.y):"st","st(1)");
    return result;
}

static long double turnAngleInstructions(long double acosResult,const Vec2& forward,
                                         const Vec2& direction,bool tank)
{
    // ELF 002C62D2..002C634A / 002C822D..002C829D. Relocated operands;
    // JB/JA retain the ordered sign tests, and JP excludes unordered equality.
    const float halfPi=1.570796371f,negative=-halfPi,pi=3.141592741f;
    long double result;
    __asm__ volatile(
        "fldt %[acos]; fsubs %[half]; flds %[low]; fucomip %%st(1),%%st; ja 1f; "
        "flds %[half]; fxch; fucomi %%st(1),%%st; ja 2f; fstp %%st(1); jmp 3f; "
        "1: fstp %%st(0); flds %[low]; jmp 3f; "
        "2: fstp %%st(0); "
        "3: flds %[fy]; fmuls %[dy]; flds %[fx]; fmuls %[dx]; faddp; "
        "fldz; fucomip %%st(1),%%st; fstp %%st(0); jbe 8f; "
        "test %[tank],%[tank]; jz 4f; fldz; fucomip %%st(1),%%st; jp 4f; jne 4f; "
        "fstp %%st(0); flds %[pi]; jmp 8f; "
        "4: fldz; fucomip %%st(1),%%st; jp 9f; jb 5f; ja 6f; "
        "9: fldz; jmp 7f; "
        "5: fld1; jmp 7f; "
        "6: fld1; fchs; "
        "7: fmuls %[half]; faddp; "
        "8: fstpt %[out]"
        :[out]"=m"(result)
        :[acos]"m"(acosResult),[half]"m"(halfPi),[low]"m"(negative),[pi]"m"(pi),
         [fx]"m"(forward.x),[fy]"m"(forward.y),[dx]"m"(direction.x),[dy]"m"(direction.y),
         [tank]"r"(static_cast<unsigned>(tank)) :"cc","st","st(1)","st(2)");
    return result;
}

static bool obstacleProjectionInstructions(const Vec2& p,const Vec2& o,const Vec2& d,
                                           const Vec2& n,float radius,float best,long double& along)
{
    // ELF 002CC1FD..002CC314, finite root path. The saved difference lanes
    // feed the side projection; the live lanes feed both square and along.
    float x,y,side;long double dx,dy,square,reach,cosine;
    // Binary80 scratch slots retain the original register operands exactly.
    __asm__ volatile("flds %4; fsubs %5; fsts %0; fstpt %2; "
                     "flds %6; fsubs %7; fsts %1; fstpt %3"
        :"=m"(x),"=m"(y),"=m"(dx),"=m"(dy)
        :"m"(p.x),"m"(o.x),"m"(p.y),"m"(o.y):"st");
    __asm__ volatile("fldt %1; fmul %%st(0); fldt %2; fmul %%st(0); faddp; fstpt %0"
        :"=m"(square):"m"(dx),"m"(dy):"st","st(1)");
    __asm__ volatile("fldt %1; fmuls %3; fldt %2; fmuls %4; faddp; fstpt %0"
        :"=m"(along):"m"(dx),"m"(dy),"m"(d.x),"m"(d.y):"st","st(1)");
    __asm__ volatile("flds %1; fld1; faddp; fstpt %0": "=m"(reach):"m"(radius):"st","st(1)");
    if (square>reach*reach) return false;
    __asm__ volatile("fldt %1; fsqrt; fldt %2; fdiv %%st(1),%%st; fstpt %0; fstp %%st(0)"
        :"=m"(cosine):"m"(square),"m"(along):"st","st(1)");
    if (static_cast<long double>(.1f)>cosine) return false;
    __asm__ volatile("flds %1; fmuls %3; flds %2; fmuls %4; faddp; fstps %0"
        :"=m"(side):"m"(x),"m"(y),"m"(n.x),"m"(n.y):"st","st(1)");
    return reach>std::fabs(side) && static_cast<long double>(best)>along;
}

static void movementInstructionCases()
{
    namespace a=dice::hfe::ai::movement_tick_arithmetic;
    namespace l=dice::hfe::ai::library_argument_arithmetic;
    unsigned ratioDifferences=0,angleDifferences=0,transformDifferences=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<2048;++i) {
            const float front=.13f+std::fabs(sample(i+40))/1024;
            const float radius=.37f,length=front+.91f,ratio=.13f;
            const float expectedRatio=tankFrontInstructions(front,radius,length);
            equal("002D3610..002D3651",a::frontRatio(front,radius,length),expectedRatio);
            volatile float oldDenominator=length-radius;
            volatile float oldNumerator=front-radius;
            if (expectedRatio!=oldNumerator/oldDenominator) ++ratioDifferences;
            const long double maximum=static_cast<long double>(front)+0x1p-30L;
            equal("002D36C5..002D36FD",a::tankSpeed(ratio,bf2x87::wide(maximum)),tankSpeedInstructions(ratio,maximum));
            const Vec2 point={front,.37f},position={.1f,-.91f};
            const Vec2 expected=tankDirectionInstructions(point,position);Vec2 actual;
            l::tankDirection(point.x,point.y,position.x,position.y,actual.x,actual.y);
            equal("002C4E08",actual.x,expected.x);equal("002C4E0D",actual.y,expected.y);
            const long double acosResult=static_cast<long double>(.13f)+0x1p-50L;
            const Vec2 forward={-.13f,-.37f},direction={.6f,.8f};
            for (bool tank:{false,true}) {
                const auto turn=t::turnAngle(bf2x87::wide(acosResult),forward,direction,tank);
                const auto expectedTurn=turnAngleInstructions(acosResult,forward,direction,tank);
                equal("002C634A/002C829D",turn,expectedTurn);
                volatile float oldAngle=static_cast<float>(acosResult)-1.570796371f;
                oldAngle=oldAngle-1.570796371f;
                if (static_cast<float>(expectedTurn)!=oldAngle) ++angleDifferences;
            }
            const Vec2 normal={-.8f,.6f};bf2x87::Real projected;long double expectedProjection;
            const bool hit=a::obstacleProjection(point,position,direction,normal,10000,100000,projected);
            equal("002CC1FD..002CC314",hit,obstacleProjectionInstructions(point,position,direction,normal,10000,100000,expectedProjection));
            if (hit) equal("002CC325",projected,expectedProjection);
            // ELF 002C0307..002C03ED and 002C03FB..002C046C use the same
            // register sequence as 002B5AF3..002B5B64, with a float store
            // of all three local lanes between transforms.
            float matrix[16]={.13f,.37f,.91f,0,.07f,.19f,-.53f,0,-.23f,.61f,.83f,0,0,0,0,1};
            const Vec3 input={front,.37f,-.91f};
            const Vec3 first=heliTransformInstructions(input,matrix);
            const Vec3 second=heliTransformInstructions(first,matrix);
            const Vec3 actualFirst=t::transform(input,matrix),actualSecond=t::transform(actualFirst,matrix);
            equal("002C03ED",actualFirst.x,first.x);equal("002C03ED",actualFirst.y,first.y);equal("002C03ED",actualFirst.z,first.z);
            equal("002C046C",actualSecond.x,second.x);equal("002C046C",actualSecond.y,second.y);equal("002C046C",actualSecond.z,second.z);
            volatile float oldProduct=matrix[4]*input.y;volatile float oldOther=matrix[0]*input.x;
            volatile float oldSum=oldProduct+oldOther;oldProduct=matrix[8]*input.z;
            if (first.x!=oldSum+oldProduct) ++transformDifferences;
        }
    }
    std::fesetround(FE_TONEAREST);
    volatile float rearX=-.13f,directionX=.6f;
    const Vec2 rear={rearX,-.37f},direction={directionX,.8f};
    for (bool tank:{false,true})
        equal("002C6483/002C829D zero rear angle",t::turnAngle(bf2x87::wide(1.570796371f),rear,direction,tank),
              turnAngleInstructions(1.570796371f,rear,direction,tank));
    for (long double angle:{-4.13L,4.13L,std::numeric_limits<long double>::quiet_NaN()})
        for (bool tank:{false,true})
            equal("002C62E4/002C823F clamps and unordered angle",t::turnAngle(bf2x87::wide(angle),rear,direction,tank),
                  turnAngleInstructions(angle,rear,direction,tank));
    equal("002D3651 distinguishes early denominator store",ratioDifferences>0,true);
    equal("002C634A/002C829D distinguishes early angle store",angleDifferences>0,true);
    equal("002C03ED distinguishes early product store",transformDifferences>0,true);
}
