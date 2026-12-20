// [TEMP] [CHOSEN, not recovered] Bridge reset width and store cases.
#pragma once
#include "bridge_instructions.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/BridgeArithmetic.h"
static void bridgeCases()
{
    namespace bridge=dice::hfe::ai::bridge_arithmetic;
    unsigned differs=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<4096;++i) {
            const Vec3 p={.1f,.3f,.7f},q={sample(i),sample(i+1),sample(i+2)};
            long double square;
            const Vec3 expected=bridgeDirectionInstructions(q,p,square);
            Vec3 actual;const auto live=bridge::difference(q,p,actual);bridge::normalize(actual,live);
            equal("00349C93 live bridge square",live,square);
            equal("00349DBF bridge X",actual.x,expected.x);
            equal("00349DCD bridge Y",actual.y,expected.y);
            equal("00349DD0 bridge Z",actual.z,expected.z);
            const float radius=static_cast<float>(i)/13;
            equal("00349BC7 stored bound",bridge::bound(bf2x87::wide(radius)),bridgeBoundInstructions(radius));
            const double dx=static_cast<double>(q.x)-p.x,dy=static_cast<double>(q.y)-p.y,dz=static_cast<double>(q.z)-p.z;
            const double ds=(dx*dx+dy*dy)+dz*dz;
            if (std::isfinite(square)&&std::isfinite(ds)) differs+=square!=ds;
        }
    }
    std::fesetround(FE_TONEAREST);
    equal("bridge squared distance discriminates early binary64",differs>0,true);
}
