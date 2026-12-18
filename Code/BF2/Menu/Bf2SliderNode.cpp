// Source placement [INFERRED] beside Bf2FixedSliderNode.
#include "Bf2SliderNode.h"
#if !DEDICATED
#include "../External/BFMeme/TypeDescriptor.h"
#include <cstring>
namespace dice { namespace meme {
namespace {
char* cloneSliderName(const char* name)
{
    if (!name) return nullptr;
    const std::size_t bytes = std::strlen(name) + 1;
    char* copy = static_cast<char*>(::operator new(bytes));
    std::memcpy(copy, name, bytes);
    return copy;
}
}
// BF2.exe 0x007CDCF0: inlined construction after BfSliderNode 0x007D4510.
Bf2SliderNode::Bf2SliderNode() : BfSliderNode(), m_name(nullptr)
{
    m_minimum = 0;
    m_maximum = 0;
    m_thumbSpan = 0;
    ::operator delete(m_name);
    m_name = nullptr;
    m_name = cloneSliderName(nullptr);
}
// BF2.exe 0x007CDB90; primary 0x00938348.
TypeDescriptor* Bf2SliderNode::getClassType()
{
    // Descriptor 0x009381F8: BF2.exe 0x007CDB10 getBaseType;
    // BF2.exe 0x007CDCF0 create; BF2.exe 0x007CDB20 addInstance;
    // BF2.exe 0x007CDB30 removeInstance; BF2.exe 0x007CDB40 getInstanceCount;
    // BF2.exe 0x007CDCD0 getInstanceSize.
    static ClassTypeDescriptor<Bf2SliderNode, BfSliderNode> type("dice::meme::Bf2SliderNode");
    return &type;
}
// BF2.exe 0x007CDB90
TypeDescriptor* Bf2SliderNode::getType() { return getClassType(); }
// BF2.exe 0x007CDCD0
unsigned int Bf2SliderNode::getObjectSize() { return sizeof(Bf2SliderNode); }
// BF2.exe 0x0054B0F0
const char* Bf2SliderNode::getName() { return m_name; }
// BF2.exe 0x007CDAD0
bool Bf2SliderNode::setName(const char* name)
{
    ::operator delete(m_name);
    m_name = nullptr;
    m_name = cloneSliderName(name);
    return true;
}
// BF2.exe 0x005A5E20
bool Bf2SliderNode::slot_0x24() { return true; }
// BF2.exe 0x007CDCE0
bool Bf2SliderNode::setDataForHud(Data* data) { m_data = data; return true; }
namespace {
// BF2.exe 0x0086C520
TypeDescriptor* const registeredBf2SliderNodeType = Bf2SliderNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(Bf2SliderNode) == 88, "client Bf2SliderNode storage");
#endif
} }
#endif
