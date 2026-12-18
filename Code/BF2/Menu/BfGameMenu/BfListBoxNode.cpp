// Source path attested by the BF2_r.exe BfGameMenu/BfListBoxNode.cpp string.
#include "BfListBoxNode.h"
#if !DEDICATED
#include "../../External/BFMeme/TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x007C32B0: factory calls Node's constructor without adding fields.
BfListBoxNode::BfListBoxNode() : Node() {}
// BF2.exe 0x007C32E0
TypeDescriptor* BfListBoxNode::getClassType()
{
    // Descriptor 0x00936440; BF2.exe 0x007C32B0 create;
    // BF2.exe 0x007C31A0 addInstance; BF2.exe 0x007C31B0 removeInstance;
    // BF2.exe 0x007C31C0 getInstanceCount; size 0x00834A10.
    static ClassTypeDescriptor<BfListBoxNode, Node> type("dice::meme::BfListBoxNode");
    return &type;
}
// BF2.exe 0x007C32E0
TypeDescriptor* BfListBoxNode::getType() { return getClassType(); }
// BF2.exe 0x00834A10
unsigned int BfListBoxNode::getObjectSize() { return sizeof(BfListBoxNode); }
namespace {
// BF2.exe 0x0086AFA0
TypeDescriptor* const registeredBfListBoxNodeType = BfListBoxNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(BfListBoxNode) == 8, "client BfListBoxNode storage");
#endif
} }
#endif
