// [TEMP] [CHOSEN, not recovered] Look-at wrapper expressions from ELF 001FA550.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/WrapperArithmetic.h"
static void wrapperCases()
{
    namespace wrapper=dice::hfe::ai::wrapper_arithmetic;
    unsigned transformDiffers=0,leadDiffers=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<4096;++i) {
            Mat4 matrix={{.13f,.37f,.91f,0,-.17f,.31f,-.71f,0,.29f,.59f,-.89f,0,.1f,.3f,.7f,1}};
            Vec3 local={sample(i),sample(i+1),sample(i+2)},expected;
            for (unsigned lane=0;lane<3;++lane) {
                const float a=lane==2 ? matrix.m[6] : matrix.m[lane],
                            b=lane==2 ? matrix.m[2] : matrix.m[lane+4],c=matrix.m[lane+8],translation=matrix.m[lane+12],
                            x=lane==2 ? local.y : local.x,y=lane==2 ? local.x : local.y;
                float result;
                // ELF 001FA671..001FA6D6: two-product sum, third product, translation.
                __asm__ volatile("flds %1; fmuls %2; flds %3; fmuls %4; faddp; "
                    "flds %5; fmuls %6; faddp; fadds %7; fstps %0"
                    :"=m"(result):"m"(a),"m"(x),"m"(b),"m"(y),"m"(c),"m"(local.z),"m"(translation):"st","st(1)");
                if (lane==0) expected.x=result;else if(lane==1) expected.y=result;else expected.z=result;
            }
            const Vec3 actual=wrapper::worldPoint(matrix,local);
            equal("001FA6DB world X",actual.x,expected.x);equal("001FA6E0 world Y",actual.y,expected.y);equal("001FA6E5 world Z",actual.z,expected.z);
            // ELF 001F9ACA..001F9B35 adds the aim offset while the Y transform is still live.
            const float offset=-.3f;float aimedY;
            __asm__ volatile("flds %1; fmuls %2; flds %3; fmuls %4; faddp; "
                "flds %5; fmuls %6; faddp; fadds %7; fadds %8; fstps %0"
                :"=m"(aimedY):"m"(matrix.m[1]),"m"(local.x),"m"(matrix.m[5]),"m"(local.y),
                 "m"(matrix.m[9]),"m"(local.z),"m"(matrix.m[13]),"m"(offset):"st","st(1)");
            const Vec3 aimed=wrapper::aimPoint(matrix,local,true,offset);
            equal("001F9A6C aiming transform X",aimed.x,expected.x);
            equal("001F9B35 live aim offset",aimed.y,aimedY);
            equal("001F9A67 aiming transform Z",aimed.z,expected.z);
            volatile float p0=matrix.m[8]*local.z,p1=matrix.m[0]*local.x,p2=matrix.m[4]*local.y,
                sum=p0+p1,twice=sum+p2,old=twice+matrix.m[12];
            if (std::isfinite(expected.x)&&std::isfinite(old)) transformDiffers+=expected.x!=old;
            const Vec3 position={.1f,.3f,.7f};long double square;
            const Vec3 normal=bridgeDirectionInstructions(expected,position,square);
            const Vec3 direction=wrapper::direction(expected,position);
            equal("001FA82D/001FAC9E direction X",direction.x,normal.x);
            equal("001FA83B/001FACAC direction Y",direction.y,normal.y);
            equal("001FA83E/001FACAF direction Z",direction.z,normal.z);
            Vec3 aimDirection;float dy;long double root,inverse;
            __asm__ volatile("flds 0(%3); fsubs 0(%4); fsts 0(%2); fmul %%st(0); "
                "flds 4(%3); fsubs 4(%4); fstps %1; flds %1; fmul %%st(0); faddp; "
                "flds 8(%3); fsubs 8(%4); fsts 8(%2); fmul %%st(0); faddp; fsqrt; fstpt %0"
                :"=m"(root),"=m"(dy):"r"(&aimDirection),"r"(&expected),"r"(&position):"memory","st","st(1)");
            aimDirection.y=dy;
            if (root!=0) {
                __asm__ volatile("fldt %1; fld1; fdivp; fstpt %0":"=m"(inverse):"m"(root):"st","st(1)");
                for (float* lane:{&aimDirection.x,&aimDirection.y,&aimDirection.z}) {
                    __asm__ volatile("flds %0; fldt %1; fmulp; fstps %0":"+m"(*lane):"m"(inverse):"st","st(1)");
                }
            }
            float actualDY;const Vec3 aimActual=wrapper::aimDirection(expected,position,actualDY);
            equal("001F9308 aiming DY spill",actualDY,dy);
            equal("001F938C aim unit X",aimActual.x,aimDirection.x);
            equal("001F93A4 aim unit Y",aimActual.y,aimDirection.y);
            equal("001F93AA aim unit Z",aimActual.z,aimDirection.z);
            Vec3 relative={.13f,.37f,.91f};const Vec3 velocity={.29f,-.17f,.59f};
            const long double flight=static_cast<long double>(i)/13;
            Vec3 wanted;const float zero=0;
            __asm__ volatile("flds %3; fldt %6; fmulp; fadds %7; fstps %0; "
                "flds %4; fadds %8; fstps %1; "
                "flds %5; fldt %6; fmulp; fadds %9; fstps %2"
                :"=m"(wanted.x),"=m"(wanted.y),"=m"(wanted.z):"m"(velocity.x),"m"(zero),"m"(velocity.z),
                 "m"(flight),"m"(relative.x),"m"(relative.y),"m"(relative.z):"st","st(1)");
            volatile float time=static_cast<float>(flight),product=velocity.x*time,oldLead=product+relative.x;
            wrapper::lead(relative,velocity,bf2x87::Real(flight));
            equal("001FAAF8 lead X",relative.x,wanted.x);equal("001FAB00 lead Y",relative.y,wanted.y);equal("001FAAFB lead Z",relative.z,wanted.z);
            const Vec3 leadPoint={.13f,.37f,.91f};const float storedLead=static_cast<float>(flight);
            const Vec3 aimLead=wrapper::aimLead(leadPoint,velocity,storedLead);Vec3 leadExpected;
            for (unsigned lane=0;lane<3;++lane) {
                const float v=lane==0 ? velocity.x : lane==1 ? velocity.y : velocity.z,
                            p=lane==0 ? leadPoint.x : lane==1 ? leadPoint.y : leadPoint.z;
                float value;
                __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0":"=m"(value):"m"(v),"m"(storedLead),"m"(p):"st");
                if(lane==0) leadExpected.x=value;else if(lane==1) leadExpected.y=value;else leadExpected.z=value;
            }
            equal("001F9651 aim lead X",aimLead.x,leadExpected.x);equal("001F9659 aim lead Y",aimLead.y,leadExpected.y);
            equal("001F965F aim lead Z",aimLead.z,leadExpected.z);
            leadDiffers+=relative.x!=oldLead;
            long double magnitude;
            __asm__ volatile("flds %1; fmul %%st(0); flds %2; fmul %%st(0); faddp; "
                "flds %3; fmul %%st(0); faddp; fsqrt; fstpt %0"
                :"=m"(magnitude):"m"(velocity.x),"m"(velocity.y),"m"(velocity.z):"st","st(1)");
            equal("001FA907/001FA9FC/001FAAA2 live root",wrapper::magnitude(velocity),magnitude);
            const Vec3 projectile={.13f,.37f,.91f};long double closingSquare,closingRoot;
            bridgeDirectionInstructions(projectile,velocity,closingSquare);
            __asm__ volatile("fldt %1; fsqrt; fstpt %0":"=m"(closingRoot):"m"(closingSquare):"st");
            equal("001FAA77 live closing root",wrapper::closing(projectile,velocity),closingRoot);
        }
    }
    std::fesetround(FE_TONEAREST);
    equal("wrapper transform discriminates early binary32",transformDiffers>0,true);
    equal("wrapper lead discriminates early binary32",leadDiffers>0,true);
}
