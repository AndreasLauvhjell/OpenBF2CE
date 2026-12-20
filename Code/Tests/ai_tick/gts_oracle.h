// [TEMP] [CHOSEN, not recovered] GTS normal corpus and width discriminators.
#pragma once
#include "gts_instructions.h"
static void gtsCases()
{
    namespace gts=dice::hfe::ai::nav_mesh_arithmetic;
    unsigned floatDiffers=0,doubleDiffers=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<4096;++i) {
            Vec3 input={sample(i),sample(i+1),sample(i+2)},actual=input;
            const Vec3 expected=gtsFloatInstructions(input);gts::normalFloat(actual);
            equal("00302B72/003039D2 Y store",actual.y,expected.y);
            equal("00302B75/003039D5 Z store",actual.z,expected.z);
            equal("00302B78/003039D8 X store",actual.x,expected.x);
            volatile float xx=input.x*input.x,yy=input.y*input.y,zz=input.z*input.z,xy=xx+yy,total=xy+zz;
            volatile float reciprocal=1.0f/::sqrtf(total),oldX=input.x*reciprocal;
            if (std::isfinite(actual.x)&&std::isfinite(oldX)) floatDiffers+=actual.x!=oldX;
            DoubleVec3 doubles={static_cast<double>(input.x)+0x1p-42,static_cast<double>(input.y)-0x1p-42,
                               static_cast<double>(input.z)+0x1p-42},got=doubles;
            const DoubleVec3 wanted=gtsDoubleInstructions(doubles);gts::normalDouble(got);
            equal("00303A20 Y store",got.y,wanted.y);equal("00303A25 Z store",got.z,wanted.z);
            equal("00303A28 X store",got.x,wanted.x);
            volatile double dx=doubles.x*doubles.x,dy=doubles.y*doubles.y,dz=doubles.z*doubles.z,
                            dxy=dx+dy,ds=dxy+dz,inv=1.0/::sqrt(ds),early=doubles.x*inv;
            if (std::isfinite(got.x)&&std::isfinite(early)) doubleDiffers+=got.x!=early;
        }
    }
    std::fesetround(FE_TONEAREST);
    equal("GTS float stores discriminate",floatDiffers>0,true);
    equal("GTS double stores discriminate",doubleDiffers>0,true);
}
