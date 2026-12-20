// [TEMP] [CHOSEN, not recovered] Exact fixture values, including NaN payloads.
#pragma once
#include <cmath>
#include <cstring>
#include <limits>
#include <type_traits>

namespace ai_fixture {
template<class A,class B> bool sameNumber(A actual,B expected)
{
    if(actual==expected)return true;
    const long double a=static_cast<long double>(actual),b=static_cast<long double>(expected);
    if(!std::isnan(a)||!std::isnan(b))return false;
    if(std::is_same<A,B>::value && std::is_floating_point<A>::value) {
        const unsigned bytes=std::is_same<A,long double>::value &&
            std::numeric_limits<long double>::digits==64 ? 10 : sizeof(A);
        return std::memcmp(&actual,&expected,bytes)==0;
    }
    // x86 extended values have ten significant representation bytes followed
    // by unspecified padding. Compare the sign, exponent and payload only.
    const unsigned bytes=std::numeric_limits<long double>::digits==64 ? 10 : sizeof(long double);
    return std::memcmp(&a,&b,bytes)==0;
}
}
