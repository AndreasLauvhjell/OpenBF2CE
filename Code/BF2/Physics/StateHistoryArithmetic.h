// [INFERRED] Placement of dedicated state-history expressions.
#pragma once
#include "ObjectNetworkArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace state_history_arithmetic {
using namespace bf2x87;
// ELF 0823242E..08232446 and the five other ring-interval overrides.
inline Real interval(float newest,float oldest,unsigned count)
{ return count ? div(sub(wide(newest),wide(oldest)),wide(count)) : wide(0); }
// ELF 082325BF..082325CB / 08232622..0823262E. The native ring's
// health slot contains integer bits; the other images keep their existing declaration.
inline int health(const float& slot) { int value; std::memcpy(&value,&slot,4); return value; }
inline void health(float& slot,int value) { std::memcpy(&slot,&value,4); }
// ELF 082328F7..082329AE: every getter result spills before CVTTSS2SI.
inline int integer(float value) { return toIntTruncate(wide(value)); }
} } }
#endif
