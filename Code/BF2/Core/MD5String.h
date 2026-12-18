// Binary MD5 digest value. FILE symbol: MD5String.cpp; [INFERRED] Core placement.
#ifndef CORE_MD5STRING_H
#define CORE_MD5STRING_H

namespace dice { namespace hfe {

class MD5String
{
public:
    // Hashes the null-terminated text, which must be non-null.
    explicit MD5String(const char* text);
    // Initializes the digest to sixteen zero bytes.
    MD5String();
    ~MD5String();
    MD5String& operator=(const MD5String& other);
    bool operator==(const MD5String& other);
    // Shipped comparisons test for any smaller/larger byte, even after an opposite byte.
    // They do not define a strict ordering suitable for ordered containers.
    bool operator<(const MD5String& other);
    bool operator>(const MD5String& other);
    bool operator<=(const MD5String& other);
    bool operator>=(const MD5String& other);

private:
    unsigned char m_digest[16]; // ELF +0x00..+0x0F; complete object size 0x10.
};

static_assert(sizeof(MD5String) == 16, "MD5String stores sixteen digest bytes");

} }
#endif
