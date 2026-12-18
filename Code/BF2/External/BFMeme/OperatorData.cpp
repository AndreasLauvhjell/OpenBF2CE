#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme Data family.
#include "OperatorData.h"
#if !DEDICATED
#include "DataFormatting.h"
#include "Stream.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x00833EB0; factory BF2.exe 0x00834090 supplies a null name.
OperatorData::OperatorData(const char* name) : Data(name), m_first(nullptr),
    m_second(nullptr), m_cachedValue(0.0f), m_text(nullptr) {}
// BF2.exe 0x00833EE0
OperatorData::~OperatorData() { ::operator delete(m_text); }
// BF2.exe 0x008342C0
unsigned int OperatorData::getObjectSize() { return sizeof(OperatorData); }
// BF2.exe 0x0082E5A0, shared with LogicalData's property visitor.
bool OperatorData::streamProperties(System* system, Stream* stream)
{
    if (!Data::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_first, "Data 1", nullptr)) return false;
    return stream->streamData(system, m_second, "Data 2", nullptr) != false;
}
// BF2.exe 0x00833F00
int OperatorData::getCharacter(System* system, int character)
{
    const float value = getFloat(system);
    if (!m_text)
    {
        m_text = static_cast<char*>(::operator new(18));
        formatStringDataFloat(value, m_text, 9);
        m_cachedValue = value;
    }
    else if (value != m_cachedValue)
    {
        formatStringDataFloat(value, m_text, 9);
        m_cachedValue = value;
    }
    return static_cast<signed char>(m_text[character]);
}
// BF2.exe 0x00833F90
float AddData::getFloat(System* system)
{
    if (!m_first || !m_second) return 0.0f;
    Data* const first = m_first;
    const float secondValue = m_second->getFloat(system);
    return bf2x87::store(bf2x87::add(bf2x87::wide(first->getFloat(system)), bf2x87::wide(secondValue)));
}
// BF2.exe 0x00833FD0
float SubData::getFloat(System* system)
{
    if (!m_first || !m_second) return 0.0f;
    Data* const second = m_second;
    const float firstValue = m_first->getFloat(system);
    return bf2x87::store(bf2x87::sub(bf2x87::wide(firstValue), bf2x87::wide(second->getFloat(system))));
}
// BF2.exe 0x00834010
float MulData::getFloat(System* system)
{
    if (!m_first || !m_second) return 0.0f;
    Data* const first = m_first;
    const float secondValue = m_second->getFloat(system);
    return bf2x87::store(bf2x87::mul(bf2x87::wide(first->getFloat(system)), bf2x87::wide(secondValue)));
}
// BF2.exe 0x00834050
float DivData::getFloat(System* system)
{
    if (!m_first || !m_second) return 0.0f;
    Data* const second = m_second;
    const float firstValue = m_first->getFloat(system);
    return bf2x87::store(bf2x87::div(bf2x87::wide(firstValue), bf2x87::wide(second->getFloat(system))));
}
// BF2.exe 0x00834300
TypeDescriptor* OperatorData::getClassType()
{
    // BF2.exe 0x00834090 create; BF2.exe 0x008340D0 addInstance;
    // BF2.exe 0x008340E0 removeInstance; BF2.exe 0x008340F0 getInstanceCount.
    static ClassTypeDescriptor<OperatorData, Data> type("dice::meme::OperatorData");
    return &type;
}
// BF2.exe 0x00834300
TypeDescriptor* OperatorData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871170
TypeDescriptor* const registeredOperatorDataType = OperatorData::getClassType();
}
// BF2.exe 0x00834340
TypeDescriptor* AddData::getClassType()
{
    // BF2.exe 0x00834200 create; BF2.exe 0x00834100 addInstance;
    // BF2.exe 0x00834110 removeInstance; BF2.exe 0x00834120 getInstanceCount.
    static ClassTypeDescriptor<AddData, OperatorData> type("dice::meme::AddData");
    return &type;
}
// BF2.exe 0x00834340
TypeDescriptor* AddData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008711B0
TypeDescriptor* const registeredAddDataType = AddData::getClassType();
}
// BF2.exe 0x00834380
TypeDescriptor* SubData::getClassType()
{
    // BF2.exe 0x00834230 create; BF2.exe 0x00834130 addInstance;
    // BF2.exe 0x00834140 removeInstance; BF2.exe 0x00834150 getInstanceCount.
    static ClassTypeDescriptor<SubData, OperatorData> type("dice::meme::SubData");
    return &type;
}
// BF2.exe 0x00834380
TypeDescriptor* SubData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871200
TypeDescriptor* const registeredSubDataType = SubData::getClassType();
}
// BF2.exe 0x008343C0
TypeDescriptor* MulData::getClassType()
{
    // BF2.exe 0x00834260 create; BF2.exe 0x00834160 addInstance;
    // BF2.exe 0x00834170 removeInstance; BF2.exe 0x00834180 getInstanceCount.
    static ClassTypeDescriptor<MulData, OperatorData> type("dice::meme::MulData");
    return &type;
}
// BF2.exe 0x008343C0
TypeDescriptor* MulData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871250
TypeDescriptor* const registeredMulDataType = MulData::getClassType();
}
// BF2.exe 0x00834400
TypeDescriptor* DivData::getClassType()
{
    // BF2.exe 0x00834290 create; BF2.exe 0x00834190 addInstance;
    // BF2.exe 0x008341A0 removeInstance; BF2.exe 0x008341B0 getInstanceCount.
    static ClassTypeDescriptor<DivData, OperatorData> type("dice::meme::DivData");
    return &type;
}
// BF2.exe 0x00834400
TypeDescriptor* DivData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008712A0
TypeDescriptor* const registeredDivDataType = DivData::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(OperatorData) == 24, "client OperatorData storage");
static_assert(sizeof(AddData) == 24 && sizeof(SubData) == 24 && sizeof(MulData) == 24 && sizeof(DivData) == 24, "client arithmetic Data storage");
#endif
} }
#endif

