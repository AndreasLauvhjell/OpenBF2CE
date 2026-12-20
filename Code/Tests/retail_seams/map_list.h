// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include <string>
namespace retail_seam {
void writeRaw(unsigned char*& p, short value);
void writeRaw(unsigned char*& p, unsigned short value);
void writeRaw(unsigned char*& p, const std::string& value);
void writeRaw(unsigned char*& p, const void* bytes, unsigned int size);
void readRaw(const unsigned char*& p, short* value);
void readRaw(const unsigned char*& p, unsigned short* value);
void readRaw(const unsigned char*& p, std::string* value);
}
