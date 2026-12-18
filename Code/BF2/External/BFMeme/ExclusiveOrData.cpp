// Path [INFERRED] beside the BFMeme logical-data family.
#include "ExclusiveOrData.h"
#if !DEDICATED
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x0082ECE0: factory inlines LogicalData construction with a null name.
ExclusiveOrData::ExclusiveOrData() : LogicalData(nullptr) {}

// BF2.exe 0x0082EFC0
TypeDescriptor* ExclusiveOrData::getClassType()
{
    // Table 0x0094B65C; ClassTypeDescriptor supplies the factory and counter slots.
    // BF2.exe 0x0082ECE0 create; BF2.exe 0x0082ED20 addInstance;
    // BF2.exe 0x0082ED30 removeInstance; BF2.exe 0x0082ED40 getInstanceCount.
    static ClassTypeDescriptor<ExclusiveOrData, LogicalData> type("dice::meme::ExclusiveOrData");
    return &type;
}
// BF2.exe 0x0082EFC0
TypeDescriptor* ExclusiveOrData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008706D0: eager discovery of the same descriptor.
TypeDescriptor* const registeredExclusiveOrDataType = ExclusiveOrData::getClassType();
}

// BF2.exe 0x0082E8D0
float ExclusiveOrData::getFloat(System* system)
{
    if (!m_first || !m_second) return 0.0f;
    const bool firstValue = m_first->getFloat(system) != 0.0f;
    // Reload the second operand after the first callback; do not short-circuit.
    const bool secondValue = m_second->getFloat(system) != 0.0f;
    return firstValue != secondValue ? 1.0f : 0.0f;
}
#if defined(_M_IX86)
static_assert(sizeof(ExclusiveOrData) == 16, "client ExclusiveOrData storage");
#endif
} }
#endif
