// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include "../../BF2/Core/MD5String.h"
namespace retail_seam {
void md5Transform(unsigned int* state, const unsigned char* block);
void md5Encode(unsigned char* output, unsigned int* input, unsigned int length);
void md5Decode(unsigned int* output, const unsigned char* input, unsigned int length);
}
