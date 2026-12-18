// Path [INFERRED] beside the BFMeme logical-data family.
#include "LessData.h"
#if !DEDICATED
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x0082EB90: factory inlines LogicalData construction with a null name.
LessData::LessData() : LogicalData(nullptr) {}

// BF2.exe 0x0082EF00
TypeDescriptor* LessData::getClassType()
{
    // Table 0x0094B584; ClassTypeDescriptor supplies the factory and counter slots.
    // BF2.exe 0x0082EB90 create; BF2.exe 0x0082EBD0 addInstance;
    // BF2.exe 0x0082EBE0 removeInstance; BF2.exe 0x0082EBF0 getInstanceCount.
    static ClassTypeDescriptor<LessData, LogicalData> type("dice::meme::LessData");
    return &type;
}
// BF2.exe 0x0082EF00
TypeDescriptor* LessData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008705E0: eager discovery of the same descriptor.
TypeDescriptor* const registeredLessDataType = LessData::getClassType();
}

// BF2.exe 0x0082E7A0
float LessData::getFloat(System* system)
{
    if (!m_first || !m_second) return 0.0f;
    // Keep the second receiver across the first callback and spill its result.
    Data* const second = m_second;
    const float firstValue = m_first->getFloat(system);
    return second->getFloat(system) > firstValue ? 1.0f : 0.0f;
}
#if defined(_M_IX86)
static_assert(sizeof(LessData) == 16, "client LessData storage");
#endif
} }
#endif
