// Path [INFERRED] beside the BFMeme logical-data family.
#include "NotEqualData.h"
#if !DEDICATED
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x0082EAB0: factory inlines LogicalData construction with a null name.
NotEqualData::NotEqualData() : LogicalData(nullptr) {}

// BF2.exe 0x0082EE80
TypeDescriptor* NotEqualData::getClassType()
{
    // Table 0x0094B458; ClassTypeDescriptor supplies the factory and counter slots.
    // BF2.exe 0x0082EAB0 create; BF2.exe 0x0082EAF0 addInstance;
    // BF2.exe 0x0082EB00 removeInstance; BF2.exe 0x0082EB10 getInstanceCount.
    static ClassTypeDescriptor<NotEqualData, LogicalData> type("dice::meme::NotEqualData");
    return &type;
}
// BF2.exe 0x0082EE80
TypeDescriptor* NotEqualData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870540: eager discovery of the same descriptor.
TypeDescriptor* const registeredNotEqualDataType = NotEqualData::getClassType();
}

// BF2.exe 0x0082E700
float NotEqualData::getFloat(System* system)
{
    if (!m_first || !m_second) return 0.0f;
    // Keep the second receiver across the first callback and spill its result.
    Data* const second = m_second;
    const float firstValue = m_first->getFloat(system);
    return firstValue != second->getFloat(system) ? 1.0f : 0.0f;
}
#if defined(_M_IX86)
static_assert(sizeof(NotEqualData) == 16, "client NotEqualData storage");
#endif
} }
#endif
