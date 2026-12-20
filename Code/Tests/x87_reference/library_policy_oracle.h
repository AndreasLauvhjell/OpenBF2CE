// [TEMP] [CHOSEN, not recovered] Independent library values for x87 instruction-body checks.
#pragma once
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#include "reference.h"
#include <cfloat>
namespace library_policy_oracle {
inline x87ref::Ext value(x87ref::Op op,float argument)
{
    std::uint32_t bits;std::memcpy(&bits,&argument,4);
    return x87ref::candidate(op,{x87ref::f32(bits),{}}).value;
}
inline long double extended(x87ref::Op op,float argument)
{
    static_assert(LDBL_MANT_DIG==64,"instruction checks require a binary80 host carrier");
    const auto bytes=value(op,argument).bytes();
    long double result=0;std::memcpy(&result,bytes.data(),10);return result;
}
inline float stored(x87ref::Op op,float argument)
{
    const auto bits=static_cast<std::uint32_t>(x87ref::toIEEE(value(op,argument),32));
    float result;std::memcpy(&result,&bits,4);return result;
}
}
#endif
