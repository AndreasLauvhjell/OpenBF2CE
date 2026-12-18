// StringToArray.cpp is attested by the ELF FILE symbol; directory placement is [INFERRED].
#include "StringUtil.h"
#include <cstdio>

namespace dice { namespace hfe {

// ELF 0x083D02F0: the local static buffer is shared across calls and has the shipped bound.
std::string floatToString(float value)
{
    static char tempBuffer[32]; // ELF local symbol 0x08ABBCE0
    std::sprintf(tempBuffer, "%.12f", static_cast<double>(value));
    return tempBuffer;
}

} }
