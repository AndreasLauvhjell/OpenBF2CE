#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme node family.
#include "ZoomNode.h"
#if !DEDICATED
#include "Data.h"
#include "Style.h"
#include "Stream.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x0082F820
ZoomNode::ZoomNode() : m_z(nullptr) {}
unsigned int ZoomNode::getObjectSize() { return sizeof(ZoomNode); } // 834800
// BF2.exe 0x0082F850
TypeDescriptor* ZoomNode::getClassType()
{
    // Table 0x0094B9B4: BF2.exe 0x0082F820 create; BF2.exe 0x0082F780 addInstance;
    // BF2.exe 0x0082F790 removeInstance; BF2.exe 0x0082F7A0 getInstanceCount.
    static ClassTypeDescriptor<ZoomNode, Node> type("dice::meme::ZoomNode");
    return &type;
}
// BF2.exe 0x0082F850
TypeDescriptor* ZoomNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870830
TypeDescriptor* const registeredZoomNodeType = ZoomNode::getClassType();
}
// BF2.exe 0x0082F740
bool ZoomNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    return stream->streamData(system, m_z, "Z", nullptr) != false;
}
// BF2.exe 0x0082F660
void ZoomNode::paint(System* system, const NodeState* state, const Rect* bounds,
                     const Rect* clip, RenderContext* context)
{
    if (m_next)
    {
        Rect zoomed = *bounds;
        if (m_z) zoomed.z = bf2x87::store(bf2x87::add(bf2x87::wide(m_z->getFloat(system)), bf2x87::wide(zoomed.z)));
        m_next->paint(system, state, &zoomed, clip, context);
    }
}
// BF2.exe 0x0082F6D0
bool ZoomNode::update(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    if (!m_next) return true;
    Rect zoomed = *bounds;
    if (m_z) zoomed.z = bf2x87::store(bf2x87::add(bf2x87::wide(m_z->getFloat(system)), bf2x87::wide(zoomed.z)));
    return m_next->update(system, state, &zoomed, delta);
}
// BF2.exe 0x0082F7B0
void ZoomNode::visitChildren(System* system, NodeState* state, const Rect* bounds, NodeVisitor* visitor)
{
    if (m_next)
    {
        Rect zoomed = *bounds;
        if (m_z) zoomed.z = bf2x87::store(bf2x87::add(bf2x87::wide(m_z->getFloat(system)), bf2x87::wide(zoomed.z)));
        visitor->visit(system, m_next, &zoomed, state);
    }
}
#if defined(_M_IX86)
static_assert(sizeof(ZoomNode) == 12, "client ZoomNode storage");
#endif
} }
#endif
