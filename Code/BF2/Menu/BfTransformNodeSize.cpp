// Source placement [INFERRED] beside the menu transform-node family.
#include "BfTransformNodeSize.h"
#if !DEDICATED
#include "../External/BFMeme/Data.h"
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x007D3400: same storage initialization as 0x007D34E0.
BfTransformNodeSize::BfTransformNodeSize() : BfTransformNode() {}
// BF2.exe 0x007D34A0
TypeDescriptor* BfTransformNodeSize::getClassType()
{
    // Descriptor 0x009396F8: BF2.exe 0x007C1C90 getBaseType (TransformNode);
    // BF2.exe 0x007D3400 create; BF2.exe 0x007D33D0 addInstance;
    // BF2.exe 0x007D33E0 removeInstance; BF2.exe 0x007D33F0 getInstanceCount.
    static ClassTypeDescriptor<BfTransformNodeSize, TransformNode> type("dice::meme::BfTransformNodeSize");
    return &type;
}
// BF2.exe 0x007D34A0
TypeDescriptor* BfTransformNodeSize::getType() { return getClassType(); }
namespace {
// BF2.exe 0x0086D1B0
TypeDescriptor* const registeredBfTransformNodeSizeType = BfTransformNodeSize::getClassType();
}
// BF2.exe 0x007D32D0
bool BfTransformNodeSize::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    // BF2.exe 0x00800880 streams the two components under separate labels.
    if (!stream->streamFloat(&m_transformedPosition.x, "X")) return false;
    if (!stream->streamFloat(&m_transformedPosition.y, "Y")) return false;
    if (!stream->streamData(system, m_widthData, "Width", nullptr)) return false;
    if (!stream->streamData(system, m_heightData, "Height", nullptr)) return false;
    if (!stream->streamNode0x84(system, m_transformedChild, "Transformed node", nullptr)) return false;
    if (m_xData) m_transformedPosition.x = m_xData->getFloat(system);
    if (m_yData) m_transformedPosition.y = m_yData->getFloat(system);
    if (m_widthData) m_transformedSize.x = m_widthData->getFloat(system);
    if (m_heightData) m_transformedSize.y = m_heightData->getFloat(system);
    return true;
}
#if defined(_M_IX86)
static_assert(sizeof(BfTransformNodeSize) == 80, "client BfTransformNodeSize storage");
#endif
} }
#endif
