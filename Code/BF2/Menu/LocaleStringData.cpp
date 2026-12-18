#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Source placement [INFERRED] beside the client menu data classes.
#include "LocaleStringData.h"
#if !DEDICATED
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include "../Platform/X87Compat.h"
#include <cstdio>
#include <cstdlib>
namespace dice { namespace meme {
namespace {
// [FRONTIER] [TEMP] [CHOSEN, not recovered]
// [RETIRE-WHEN: locale-string-system-lookup] Recover Ref2System 0x007AD790's
// +684 collaborator and typed +10 lookup, then validate cache fill and invalidation.
// Restore eager LocaleStringData registration only after those checks pass.
[[noreturn]] void localeLookupFrontier()
{
    std::fprintf(stderr, "[FRONTIER] dice::meme::LocaleStringData::getCharacter Ref2System lookup reached\n");
    std::fflush(stderr);
    std::abort();
}
}
// BF2.exe 0x007D4D20: factory inlines construction with a null name and text.
LocaleStringData::LocaleStringData() : StringData(nullptr, nullptr), m_cachedText(), m_stringId(0), m_cacheValid(false) {}
// BF2.exe 0x007D4D90: wide cache is destroyed before StringData's owned text.
LocaleStringData::~LocaleStringData() {}
// BF2.exe 0x007D4DD0
TypeDescriptor* LocaleStringData::getClassType()
{
    // Descriptor 0x00939E6C: BF2.exe 0x007D4D10 getBaseType;
    // BF2.exe 0x007D4D20 create; BF2.exe 0x007D4D60 addInstance;
    // BF2.exe 0x007D4D70 removeInstance; BF2.exe 0x007D4D80 getInstanceCount.
    static ClassTypeDescriptor<LocaleStringData, StringData> type("dice::meme::LocaleStringData");
    return &type;
}
// BF2.exe 0x007D4DD0
TypeDescriptor* LocaleStringData::getType() { return getClassType(); }
// BF2.exe 0x00504E70; original size is 48, including its compiler's STL string.
unsigned int LocaleStringData::getObjectSize() { return sizeof(LocaleStringData); }
// [CHOSEN, not recovered] BF2.exe 0x0086D2D0 registers this descriptor eagerly;
// registration waits for locale-string-system-lookup recovery and validation above.

// BF2.exe 0x007D4BD0
bool LocaleStringData::setString(System* system, const char* value)
{
    const float numeric = value ? static_cast<float>(std::atof(value)) : 0.0f;
    setFloat(system, numeric);
    return true;
}
// BF2.exe 0x007D4C10
bool LocaleStringData::setFloat(System*, float value)
{
    m_cacheValid = false;
    m_stringId = bf2x87::toIntTruncate(bf2x87::add(bf2x87::wide(value), bf2x87::wide(0.5f)));
    return true;
}
// BF2.exe 0x007D4C40
float LocaleStringData::getFloat(System*) { return static_cast<float>(m_stringId); }
// BF2.exe 0x007D4CC0
void LocaleStringData::invalidate() { m_cacheValid = false; }
// BF2.exe 0x007D4CD0
bool LocaleStringData::streamProperties(System* system, Stream* stream)
{
    if (!Object::streamProperties(system, stream)) return false;
    return stream->streamInt(&m_stringId, "Int") != false;
}
// BF2.exe 0x007D4C50; cache-hit arm recovered, cache fill remains a named stop.
int LocaleStringData::getCharacter(System*, int character)
{
    if (!m_cacheValid) {
        m_cacheValid = true;
        localeLookupFrontier();
    }
    if (!m_cachedText.empty() && character < static_cast<int>(m_cachedText.size()))
        return static_cast<unsigned short>(m_cachedText.data()[character]);
    return 0;
}
} }
#endif
