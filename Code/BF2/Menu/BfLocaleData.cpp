#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Individual source placement [INFERRED] beside the client locale data family.
#include "BfLocaleData.h"
#if !DEDICATED
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include "../External/BFMeme/DataFormatting.h"
#include "../IO/Localization/ExcelLexicon.h"
#include "../Platform/X87Compat.h"
#include "../Core/PerfCache.h"   // [TEMP] 004C
#include <cmath>
#include <cstdio>
#include <cstring>
namespace dice { namespace meme {
// BF2.exe 0x007CA7B0: factory inlines Data construction with a null name.
BfLocaleData::BfLocaleData()
    : Data(nullptr), m_text(""), m_valid(nullptr), m_translated(0), m_previous(-1), m_registered(0) {}
// BF2.exe 0x007CA8D0
BfLocaleData::~BfLocaleData() {}
// BF2.exe 0x007CA9D0
TypeDescriptor* BfLocaleData::getClassType()
{
    // Descriptor 0x00937544; BF2.exe 0x007CA7B0 create;
    // BF2.exe 0x007CA810 addInstance; BF2.exe 0x007CA820 removeInstance;
    // BF2.exe 0x007CA830 getInstanceCount; BF2.exe 0x007CA890 getInstanceSize.
    static ClassTypeDescriptor<BfLocaleData, Data> type("dice::meme::BfLocaleData");
    return &type;
}
// BF2.exe 0x007CA9D0
TypeDescriptor* BfLocaleData::getType() { return getClassType(); }
// BF2.exe 0x007CA890; retail 52 includes its compiler's string representation.
unsigned int BfLocaleData::getObjectSize() { return sizeof(BfLocaleData); }
// BF2.exe 0x007CA390
void BfLocaleData::resetLocale(System* system)
{
    if (m_valid) m_valid->setFloat(system, 0.0f);
    m_translated = 0;
    m_previous = -1;
}
// BF2.exe 0x007CA410: deliberately bypasses the inherited property visitor.
bool BfLocaleData::streamProperties(System* system, Stream* stream)
{
    return stream->streamData(system, m_valid, "Valid", nullptr) != false;
}
// BF2.exe 0x007CA440: the receiver is unused; the lexicon lookup is unconditional.
std::wstring BfLocaleData::localize(const std::string& key)
{
    return static_cast<dice::hfe::io::ILexicon*>(dice::hfe::io::lexicon)->getString(key);
}
// BF2.exe 0x007CA950: factory inlines Node construction.
BfLocaleNode::BfLocaleNode() : m_locale(nullptr), m_flag(true), m_stable(0) {}
// BF2.exe 0x007CA8A0; no owned resources.
BfLocaleNode::~BfLocaleNode() {}
// BF2.exe 0x007CA990
TypeDescriptor* BfLocaleNode::getClassType()
{
    // Descriptor 0x00937524; BF2.exe 0x007CA950 create;
    // BF2.exe 0x007CA780 addInstance; BF2.exe 0x007CA790 removeInstance;
    // BF2.exe 0x007CA7A0 getInstanceCount; size 0x00828D50.
    static ClassTypeDescriptor<BfLocaleNode, Node> type("dice::meme::BfLocaleNode");
    return &type;
}
// BF2.exe 0x007CA990
TypeDescriptor* BfLocaleNode::getType() { return getClassType(); }
// BF2.exe 0x00828D50
unsigned int BfLocaleNode::getObjectSize() { return sizeof(BfLocaleNode); }
// BF2.exe 0x007CAB10
bool BfLocaleNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    TypeDescriptor* const type = BfLocaleData::getClassType();
    return stream->streamData(system, m_locale, "Locale", type) != false;
}
// BF2.exe 0x007CA3C0
bool BfLocaleNode::updateSelf(System* system, const NodeState*, const Rect*, float)
{
    BfLocaleData* const locale = static_cast<BfLocaleData*>(m_locale);
    if (locale) {
        const int count = locale->m_translated;
        if (locale->m_previous == count) {
            ++m_stable;
            if (m_stable >= 10 && locale->m_valid)
                locale->m_valid->setFloat(system, 1.0f);
        } else locale->m_previous = count;
    }
    return true;
}
// BF2.exe 0x007CA460
BfLocaleStringData::BfLocaleStringData(const char* name)
    : Data(name), m_text(), m_valid(nullptr), m_stringId(nullptr), m_locale(nullptr),
      m_register(true), m_counted(false), m_newline(false)
{
    m_text = L"";
}
// BF2.exe 0x007CA910
BfLocaleStringData::~BfLocaleStringData() {}
// BF2.exe 0x007CAA10
TypeDescriptor* BfLocaleStringData::getClassType()
{
    // Descriptor 0x00937564; BF2.exe 0x007CA840 create;
    // BF2.exe 0x007CA860 addInstance; BF2.exe 0x007CA870 removeInstance;
    // BF2.exe 0x007CA880 getInstanceCount; BF2.exe 0x007CA890 getInstanceSize.
    static ClassTypeDescriptor<BfLocaleStringData, Data> type("dice::meme::BfLocaleStringData");
    return &type;
}
// BF2.exe 0x007CAA10
TypeDescriptor* BfLocaleStringData::getType() { return getClassType(); }
// BF2.exe 0x007CA890; retail 52 includes its compiler's wide-string representation.
unsigned int BfLocaleStringData::getObjectSize() { return sizeof(BfLocaleStringData); }
// BF2.exe 0x007CA4B0
bool BfLocaleStringData::setString(System* system, const char* text)
{
    if (!m_stringId || !m_valid || !m_locale) return false;
    static_cast<BfLocaleData*>(m_locale)->resetLocale(system);
    m_stringId->setString(system, text);
    return true;
}
// BF2.exe 0x007CA4F0
bool BfLocaleStringData::setFloat(System* system, float value)
{
    if (!m_valid || !m_locale) return false;
    static_cast<BfLocaleData*>(m_locale)->resetLocale(system);
    // 737FD0 formats with the runtime's seven fractional digits into 32 bytes.
    char text[32];
    formatStringDataFloat(value, text, 7);
    setString(system, text);
    return true;
}
// BF2.exe 0x007CA570
float BfLocaleStringData::getFloat(System* system)
{
    if (!m_stringId) return 0.0f;
    return m_stringId->getFloat(system);
}
// BF2.exe 0x007CA590
int BfLocaleStringData::getCharacter(System* system, int character)
{
    if (!m_stringId || !m_valid) return 0;
    if (m_newline) {
        m_newline = false;
        if (character != 0) return 13;
    }
    const double valid = m_valid->getFloat(system);
    const int integral = bf2x87::toIntTruncate(bf2x87::wideExact(std::floor(valid)));
    if (integral == 0) {
        // Retail reserves 4096 wide elements but passes 8192 to the extractor.
        // Preserve the shipped capacity mismatch rather than enlarging the buffer.
        wchar_t wide[4096];
        char key[4096];
        m_stringId->getWideString(system, wide, 8192);
        const int length = m_stringId->getString(system, key, 4096);
        if (length == 0) m_text = wide;
        else if (m_locale) {
            m_text = static_cast<BfLocaleData*>(m_locale)->localize(std::string(key));
            if (!m_counted) {
                ++static_cast<BfLocaleData*>(m_locale)->m_translated;
                m_counted = true;
            }
        } else m_text = wide;
    } else {
        m_counted = false;
        if (m_text.empty() && m_locale)
            static_cast<BfLocaleData*>(m_locale)->resetLocale(system);
    }
    if (m_text.empty() || static_cast<int>(m_text.size()) <= character) return 0;
    const wchar_t* const text = m_text.c_str();
    // [CHOSEN, not recovered] 004C openbf2.perf.cache.hudtext: retail formats both characters with "%c%c" and
    // compares the result with "\n". %c keeps the low byte of each, so the two bytes can be tested directly.
    namespace pc = ::dice::hfe::perfcache;
    const bool direct = static_cast<unsigned char>(text[character]) == '\\'
        && static_cast<unsigned char>(text[character + 1]) == 'n';
    bool newline = direct;
    if (!pc::on(pc::HudText) || pc::verify()) {
        char pair[8];
        std::sprintf(pair, "%c%c", static_cast<unsigned short>(text[character]),
                     static_cast<unsigned short>(text[character + 1]));
        newline = std::strcmp(pair, "\\n") == 0;
        if (pc::on(pc::HudText) && newline != direct)
            pc::mismatch(pc::HudText);
        pc::done(pc::HudText);
    } else {
        pc::skipped(pc::HudText);
    }
    if (newline) {
        m_newline = true;
        return 10;
    }
    return static_cast<unsigned short>(m_text.c_str()[character]);
}
// BF2.exe 0x007CAA50
bool BfLocaleStringData::streamProperties(System* system, Stream* stream)
{
    if (!Object::streamProperties(system, stream)) return false;
    TypeDescriptor* const type = BfLocaleData::getClassType();
    if (!stream->streamData(system, m_locale, "Locale", type)) return false;
    if (!stream->streamData(system, m_valid, "Valid", nullptr)) return false;
    if (!stream->streamData(system, m_stringId, "String Id", nullptr)) return false;
    if (m_locale && m_register) {
        ++static_cast<BfLocaleData*>(m_locale)->m_registered;
        m_register = false;
    }
    return true;
}
namespace {
// BF2.exe 0x0086B740
TypeDescriptor* const registeredBfLocaleNodeType = BfLocaleNode::getClassType();
// BF2.exe 0x0086B780
TypeDescriptor* const registeredBfLocaleDataType = BfLocaleData::getClassType();
// BF2.exe 0x0086B7D0
TypeDescriptor* const registeredBfLocaleStringDataType = BfLocaleStringData::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(BfLocaleNode) == 20, "client BfLocaleNode storage");
#endif
} }
#endif
