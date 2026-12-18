// Non-reflected CRC-32 with polynomial 0x04C11DB7, initial and final XOR 0xFFFFFFFF.
// [INFERRED] Header placement beside the file wrapper used by Crc32.cpp.
#ifndef IO_FILE_CRC32_H
#define IO_FILE_CRC32_H

#include <string>

namespace dice { namespace hfe { namespace io {

class Crc32
{
public:
    ~Crc32();
    static bool calcFileCheckSum(const std::string& name, unsigned int* checksum,
                                unsigned short offset, unsigned short size);
    static void crc32(unsigned int* checksum, unsigned char* data, int size);
    static void initCrc32();

private:
    static unsigned int* m_crc32Table; // ELF 0x08AC3800, shared by all instances.
};

} } }
#endif
