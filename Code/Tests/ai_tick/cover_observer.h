// [TEMP] [CHOSEN, not recovered] Preserve real cover arithmetic while recording
// the call boundaries selected by the production body in this fixture.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/CoverTickArithmetic.h"
namespace retail_seam { namespace ai_tick {
struct CoverArithmeticCalls {
    unsigned factors=0,denominators=0,multipliers=0,quadrants=0;
    int first=-1,second=-1;
    bool fire=false;
    float factor=0,denominator=0,multiplier=0;
    float previous=0,rating=0,best=0;
};
extern CoverArithmeticCalls coverArithmeticCalls;
}}
namespace dice { namespace hfe { namespace ai { namespace observed_cover_tick_arithmetic {
void quadrants(const Vec3&,const Vec3&,bool,int&,int&);
using cover_tick_arithmetic::threatDistance;
using cover_tick_arithmetic::direction;
using cover_tick_arithmetic::along;
float dimensionFactor(float,float,float,float);
float denominator(const Vec3&,const Vec3&,float);
float multiplier(float,float,float);
}}}}
