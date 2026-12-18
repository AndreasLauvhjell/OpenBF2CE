// Path [INFERRED] beside the BFMeme logical-data family.
#include "LessEqualData.h"
#if !DEDICATED
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x0082EB20: factory inlines LogicalData construction with a null name.
LessEqualData::LessEqualData() : LogicalData(nullptr) {}

// BF2.exe 0x0082EEC0
TypeDescriptor* LessEqualData::getClassType()
{
    // Table 0x0094B4EC; ClassTypeDescriptor supplies the factory and counter slots.
    // BF2.exe 0x0082EB20 create; BF2.exe 0x0082EB60 addInstance;
    // BF2.exe 0x0082EB70 removeInstance; BF2.exe 0x0082EB80 getInstanceCount.
    static ClassTypeDescriptor<LessEqualData, LogicalData> type("dice::meme::LessEqualData");
    return &type;
}
// BF2.exe 0x0082EEC0
TypeDescriptor* LessEqualData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870590: eager discovery of the same descriptor.
TypeDescriptor* const registeredLessEqualDataType = LessEqualData::getClassType();
}

// BF2.exe 0x0082E750
float LessEqualData::getFloat(System* system)
{
    if (!m_first || !m_second) return 0.0f;
    // Keep the second receiver across the first callback and spill its result.
    Data* const second = m_second;
    const float firstValue = m_first->getFloat(system);
    return second->getFloat(system) >= firstValue ? 1.0f : 0.0f;
}
#if defined(_M_IX86)
static_assert(sizeof(LessEqualData) == 16, "client LessEqualData storage");
#endif
} }
#endif
