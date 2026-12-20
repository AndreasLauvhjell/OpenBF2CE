// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Game/MapList.cpp"
#include "map_list.h"

namespace retail_seam {
void writeRaw(unsigned char*& p, short value) { ::write_raw(p, value); }
void writeRaw(unsigned char*& p, unsigned short value) { ::write_raw(p, value); }
void writeRaw(unsigned char*& p, const std::string& value) { ::write_raw(p, value); }
void writeRaw(unsigned char*& p, const void* bytes, unsigned int size) { ::write_raw(p, bytes, size); }
void readRaw(const unsigned char*& p, short* value) { ::read_raw(p, value); }
void readRaw(const unsigned char*& p, unsigned short* value) { ::read_raw(p, value); }
void readRaw(const unsigned char*& p, std::string* value) { ::read_raw(p, value); }
}
