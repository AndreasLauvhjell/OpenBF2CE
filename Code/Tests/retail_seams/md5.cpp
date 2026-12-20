// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Core/MD5String.cpp"
#include "md5.h"

namespace retail_seam {
void md5Transform(unsigned int* state, const unsigned char* block) { dice::hfe::MD5Transform(state, block); }
void md5Encode(unsigned char* output, unsigned int* input, unsigned int length) { dice::hfe::MD5Encode(output, input, length); }
void md5Decode(unsigned int* output, const unsigned char* input, unsigned int length) { dice::hfe::MD5Decode(output, input, length); }
}
