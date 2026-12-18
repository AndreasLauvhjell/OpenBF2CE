#include "MD5String.h"
#include "../External/GameSpy/md5.h"

#include <cstring>

namespace dice { namespace hfe {

// ELF 0x083C4F20 / 0x083C4FB0. Uses the existing RSA Data Security, Inc.
// MD5 Message-Digest Algorithm implementation for the original MD5 helper operations.
// The original inlines MD5Init and calls its own library copy of these routines,
// dice::hfe::MD5Update (ELF 0x083C5240) and dice::hfe::MD5Final (ELF 0x083C5330).
MD5String::MD5String(const char* text)
{
    MD5_CTX context;
    MD5Init(&context);
    MD5Update(&context, reinterpret_cast<unsigned char*>(const_cast<char*>(text)),
              static_cast<unsigned int>(std::strlen(text)));
    MD5Final(m_digest, &context);
}

// ELF 0x083C5040 / 0x083C5070.
MD5String::MD5String()
{
    std::memset(m_digest, 0, sizeof(m_digest));
}

// ELF 0x083C50A0 / 0x083C50B0: no work.
MD5String::~MD5String() {}

// ELF 0x083C50C0.
MD5String& MD5String::operator=(const MD5String& other)
{
    if (this != &other)
        std::memcpy(m_digest, other.m_digest, sizeof(m_digest));
    return *this;
}

// ELF 0x083C50F0.
bool MD5String::operator==(const MD5String& other)
{
    for (int i = 0; i < 16; ++i)
        if (m_digest[i] != other.m_digest[i])
            return false;
    return true;
}

// ELF 0x083C5120.
bool MD5String::operator<(const MD5String& other)
{
    for (int i = 0; i < 16; ++i)
        if (m_digest[i] < other.m_digest[i])
            return true;
    return false;
}

// ELF 0x083C5150.
bool MD5String::operator>(const MD5String& other)
{
    for (int i = 0; i < 16; ++i)
        if (m_digest[i] > other.m_digest[i])
            return true;
    return false;
}

// ELF 0x083C5180.
bool MD5String::operator<=(const MD5String& other)
{
    return *this < other || *this == other;
}

// ELF 0x083C51E0.
bool MD5String::operator>=(const MD5String& other)
{
    return *this > other || *this == other;
}

} }
