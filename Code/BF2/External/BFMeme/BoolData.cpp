// [INFERRED] path. Complete client primary94B0F8, metadata94B1DC and all
// differing bodies read before recovery. Unlike Node, Data's28 slots are
// complete; no partial-interface publication or callable frontier is needed.
#include "BoolData.h"
#include "RuntimeStrings.h"
#if !DEDICATED
#include "Stream.h"
#include "TypeDescriptor.h"
#include <cstring>
namespace dice { namespace meme {

BoolData::BoolData() : Data(nullptr), m_value(false), m_field09(0) {}
BoolData::~BoolData() {}
// BF2.exe 0x0082DF80
TypeDescriptor* BoolData::getClassType()
{
    // Independent counterA39928; descriptorA3992C has the complete eight slots.
    // BF2.exe 0x0082DF30 addInstance.
    // BF2.exe 0x0082DF40 removeInstance.
    // BF2.exe 0x0082DF50 getInstanceCount.
    static ClassTypeDescriptor<BoolData, Data> type("dice::meme::BoolData");
    return &type;
}
TypeDescriptor* BoolData::getType() { return getClassType(); }
unsigned int BoolData::getObjectSize() { return sizeof(BoolData); }
namespace {
// CRT96E0D8 ->8703A0 registers the same descriptor and stores it atA39940.
TypeDescriptor* const registeredBoolDataType = BoolData::getClassType();
}

// BF2.exe 0x0082DDB0
bool BoolData::streamProperties(System* system, Stream* stream)
{
    if (!Data::streamProperties(system, stream)) return false;
    return stream->streamBool(&m_value, "Value <do not edit>") != false;
}
// BF2.exe 0x0082DCE0
bool BoolData::setFloat(System*, float value)
{
    m_value = value == 1.0f;
    return true;
}
// BF2.exe 0x0082DC90
bool BoolData::setString(System*, const char* value)
{
    m_value = _stricmp(value, "true") == 0 || compareRuntimeStrings(value, "1") == 0;
    return true;
}
// BF2.exe 0x0082DD10
float BoolData::getFloat(System*)
{
    // Retail tests the stored byte for exactly1; text tests nonzero instead.
    return *reinterpret_cast<const unsigned char*>(&m_value) == 1 ? 1.0f : 0.0f;
}
// BF2.exe 0x0082DF60
int BoolData::getCharacter(System*, int character)
{
    const bool value = *reinterpret_cast<const unsigned char*>(&m_value) != 0;
    return booleanCharacter(value, character);
}

#if defined(_M_IX86)
static_assert(sizeof(BoolData) == 12, "client BFMeme BoolData");
static_assert(sizeof(ClassTypeDescriptor<BoolData, Data>) == 16, "BoolData metadata");
#endif
} }
#endif
