// Crc32.cpp is attested by the ELF FILE symbol; directory placement is [INFERRED].
// [PLATFORM] Only the Linux implementation is attested here.
#if !defined(_WIN32)
#include "Crc32.h"
#include "File.h"
#include "../../Core/System.h"

namespace dice { namespace hfe { namespace io {

unsigned int* Crc32::m_crc32Table = 0;

// ELF 0x08434D60 / 0x08434D90. Destroying any instance releases the shared table.
Crc32::~Crc32()
{
    if (m_crc32Table)
    {
        delete[] m_crc32Table;
        m_crc32Table = 0;
    }
}

// ELF 0x08434DC0. A zero size uses the full file size, even with a nonzero offset.
bool Crc32::calcFileCheckSum(const std::string& name, unsigned int* checksum,
                            unsigned short offset, unsigned short size)
{
    g_system->getExactTime();
    File file;
    if (!file.open(name, static_cast<FileMode>(2), static_cast<FileAccess>(0), 0))
        return false;
    if (!m_crc32Table)
        initCrc32();
    int remaining = size;
    if (size == 0)
        remaining = file.getSize();
    unsigned int value = 0xFFFFFFFFu;
    file.seek(static_cast<SeekOrigin>(0), offset);
    unsigned char byte;
    while (file.read(byte) && remaining-- > 0)
        value = (value << 8) ^ m_crc32Table[byte ^ (value >> 24)];
    *checksum = ~value;
    file.close();
    return true;
}

// ELF 0x08434EF0. Nonpositive lengths produce zero without reading the data pointer.
void Crc32::crc32(unsigned int* checksum, unsigned char* data, int size)
{
    if (!m_crc32Table)
        initCrc32();
    unsigned int value = 0xFFFFFFFFu;
    while (size > 0)
    {
        const unsigned char byte = *data;
        --size;
        ++data;
        value = (value << 8) ^ m_crc32Table[byte ^ (value >> 24)];
    }
    *checksum = ~value;
}

// ELF 0x08434F60. Reinitialization reuses the existing allocation.
void Crc32::initCrc32()
{
    if (!m_crc32Table)
        m_crc32Table = new unsigned int[256];
    for (int i = 0; i < 256; ++i)
    {
        unsigned int value = static_cast<unsigned int>(i) << 24;
        for (int bit = 8; bit > 0; --bit)
        {
            const bool highBit = static_cast<int>(value) < 0;
            value *= 2;
            if (highBit)
                value ^= 0x04C11DB7u;
        }
        m_crc32Table[i] = value;
    }
}

} } }
#endif
