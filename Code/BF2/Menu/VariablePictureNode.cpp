// Source placement [INFERRED]; descriptor names dice::meme::VariablePictureNode.
#include "VariablePictureNode.h"
#if !DEDICATED
#include "../External/BFMeme/Data.h"
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/System.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include <string>
namespace dice { namespace meme {
// BF2.exe 0x007CAFB0: factory inlines construction, with four null members.
VariablePictureNode::VariablePictureNode()
    : PictureNode(0), m_first(nullptr), m_middle(nullptr), m_last(nullptr) {}
// BF2.exe 0x007CAFF0; primary table 0x009376C8 adds no Node slots.
TypeDescriptor* VariablePictureNode::getClassType()
{
    // Descriptor 0x009376A8: BF2.exe 0x007CAFB0 create;
    // BF2.exe 0x007CAF80 addInstance; BF2.exe 0x007CAF90 removeInstance;
    // BF2.exe 0x007CAFA0 getInstanceCount; base getter 0x008375E0 names Node.
    static ClassTypeDescriptor<VariablePictureNode, Node> type("dice::meme::VariablePictureNode");
    return &type;
}
// BF2.exe 0x007CAFF0
TypeDescriptor* VariablePictureNode::getType() { return getClassType(); }
// BF2.exe 0x008342C0
unsigned int VariablePictureNode::getObjectSize() { return sizeof(VariablePictureNode); }
namespace {
// BF2.exe 0x0086B860
TypeDescriptor* const registeredVariablePictureNodeType = VariablePictureNode::getClassType();
}
// BF2.exe 0x007CAF10
bool VariablePictureNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_first, "First part", nullptr)) return false;
    if (!stream->streamData(system, m_middle, "Middle part", nullptr)) return false;
    return stream->streamData(system, m_last, "Last part", nullptr) != false;
}
// BF2.exe 0x007CAE20
bool VariablePictureNode::updateSelf(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    std::string name("");
    name.reserve(1024);
    char fragment[256];
    if (m_first) { m_first->getString(system, fragment, 256); name += fragment; }
    if (m_middle) { m_middle->getString(system, fragment, 256); name += fragment; }
    if (m_last) { m_last->getString(system, fragment, 256); name += fragment; }
    m_texture = system->loadTexture(name.c_str(), true);
    return Node::updateSelf(system, state, bounds, delta);
}
#if defined(_M_IX86)
static_assert(sizeof(VariablePictureNode) == 24, "client VariablePictureNode storage");
#endif
} }
#endif
