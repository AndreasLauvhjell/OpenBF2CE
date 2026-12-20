// Binary MD5 digest value. FILE symbol: MD5String.cpp; [INFERRED] Core placement.
#ifndef CORE_MD5STRING_H
#define CORE_MD5STRING_H

namespace dice { namespace hfe {

// Engine digest state; the codecs always process little-endian 32-bit words.
struct MD5_CTX
{
    unsigned int state[4]; // ELF +0x00
    unsigned int count[2]; // ELF +0x10: bit count, low word first
    unsigned char buffer[64]; // ELF +0x18
};

// Adds bytes to an initialized context, retaining any partial block.
void MD5Update(MD5_CTX* context, const unsigned char* input, unsigned int length);
// Appends padding and length and emits sixteen bytes; the context is retained.
void MD5Final(unsigned char* digest, MD5_CTX* context);
// Transforms one complete 64-byte block into the four-word state.
void MD5Transform(unsigned int* state, const unsigned char* block);
// Length is a multiple of four, measured in bytes. Buffers must have that extent.
void MD5Encode(unsigned char* output, unsigned int* input, unsigned int length);
void MD5Decode(unsigned int* output, const unsigned char* input, unsigned int length);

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
