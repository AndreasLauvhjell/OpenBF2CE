// Live camera-angle folds and explicit primary-heightmap boundary stores.
// [INFERRED] Helper names and grouping; instruction ranges accompany each expression.
#ifndef BF2_AI_CAMERAARITHMETIC_H
#define BF2_AI_CAMERAARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace camera_arithmetic {
// bf2 08413D14..08413D3C / 08414050..08414078 / 084142D0..084142F0.
inline bf2x87::Real fold(bf2x87::Real angle)
{
    using namespace bf2x87;
    const Real sign=angle>wide(0) ? wide(1) : wide(0)>angle ? wide(-1) : wide(0);
    return sign*wide(3.1415927f)-angle;
}

// bf2 0840C43C/47C/4BC/4FC: binary64 argument; binary32 result; CVTTSS2SI.
inline int primaryBoundary(bf2x87::Real value,bool maximum)
{
    const double argument=bf2x87::storeDouble(value);
    const double integral=maximum ? std::ceil(argument) : std::floor(argument);
    const float result=bf2x87::store(bf2x87::wide(integral));
    return bf2x87::toIntTruncate(bf2x87::wide(result));
}
}}}}
#endif
#endif
