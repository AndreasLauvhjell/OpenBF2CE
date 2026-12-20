// [INFERRED] path. Primary939A70, metadata939B48, constructor7D3AC0,
// destructor7D3B10, factory7D3B50, streamProperties7D3A20 and paintSelf7D39B0
// were read in full. The class adds no virtual slot to Node.
#include "TextNode.h"
#if !DEDICATED
#include "ColorEffect.h"
#include "Data.h"
#include "Style.h"
#include "Stream.h"
#include "System.h"
#include "TypeDescriptor.h"
#include <new>
namespace dice { namespace meme {

// BF2.exe 0x008361A0, inlined constructor calls Node 0x0082C160.
TextNode::TextNode() : m_style(nullptr), m_string(nullptr) {}
// BF2.exe 0x00834800
unsigned int TextNode::getObjectSize() { return sizeof(TextNode); }
// BF2.exe 0x008361E0
TypeDescriptor* TextNode::getClassType()
{
    // Table 0x0094E16C: BF2.exe 0x008375E0 getBaseType;
    // BF2.exe 0x008361A0 create; BF2.exe 0x00836170 addInstance;
    // BF2.exe 0x00836180 removeInstance; BF2.exe 0x00836190 getInstanceCount.
    static ClassTypeDescriptor<TextNode, Node> type("dice::meme::TextNode");
    return &type;
}
// BF2.exe 0x008361E0
TypeDescriptor* TextNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871710.
TypeDescriptor* const registeredTextNodeType = TextNode::getClassType();
}
// BF2.exe 0x00836110
bool TextNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_string, "String", nullptr)) return false;
    return stream->streamStyle(system, m_style, "Style", nullptr) != false;
}
// BF2.exe 0x008360E0
void TextNode::paintSelf(System* system, const NodeState*, const Rect* bounds,
                         const Rect* clip, RenderContext* context)
{
    Data* const string = m_string;
    if (!string) return;
    Style* const style = m_style;
    if (!style) return;
    drawStyledText(system, style, bounds, clip, context, string, 0);
}

// BF2.exe 0x007D3AC0
BfTextNode::BfTextNode()
    : m_style(nullptr), m_string(nullptr), m_type(nullptr), m_shadow(nullptr)
{
    // The shadow effect is the node's own: opaque black, allocated eagerly and
    // released by the destructor through its virtual teardown.
    void* allocation = ::operator new(sizeof(ColorEffect));
    m_shadow = allocation
        ? new(allocation) ColorEffect(0.0f, 0.0f, 0.0f, 1.0f) : nullptr;
}
// BF2.exe 0x007D3990
BfTextNode::~BfTextNode()
{
    // Retail invokes the effect's deleting destructor (slot 0 with flag 1).
    delete m_shadow;
}
// BF2.exe 0x007D3B70
TypeDescriptor* BfTextNode::getClassType()
{
    // Complete eight-slot metadata939B48; independent counter.
    // BF2.exe 0x007D3A90 addInstance.
    // BF2.exe 0x007D3AA0 removeInstance.
    // BF2.exe 0x007D3AB0 getInstanceCount.
    static ClassTypeDescriptor<BfTextNode, Node> type("dice::meme::BfTextNode");
    return &type;
}
TypeDescriptor* BfTextNode::getType() { return getClassType(); }
unsigned int BfTextNode::getObjectSize() { return sizeof(BfTextNode); }
namespace {
TypeDescriptor* const registeredBfTextNodeType = BfTextNode::getClassType();
}

// BF2.exe 0x007D3A20
bool BfTextNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_string, "String", nullptr)) return false;
    if (!stream->streamStyle(system, m_style, "Style", nullptr)) return false;
    return stream->streamData(system, m_type, "Type", nullptr) != false;
}

// The node paints nothing at all without both a string and a type, and
// the type's float value gates it: only a truncated zero draws. The bounds
// rectangle is mutated through its const pointer - retail shifts the baseline
// down by one before handing it to the style. Keep that.
// BF2.exe 0x007D39B0
void BfTextNode::paintSelf(System* system, const NodeState* state,
                          const Rect* bounds, const Rect* clip,
                          RenderContext* context)
{
    if (!m_string) return;
    if (!m_type) return;
    if (static_cast<int>(m_type->getFloat(system)) != 0) return;
    Rect* const writable = const_cast<Rect*>(bounds);
    writable->y += 1.0f;
    drawStyledText(system, m_style, writable, clip, context, m_string, 0);
}

// 838460, __fastcall with the System and Style in registers. Name [INFERRED].
// BF2.exe 0x00838460
void drawStyledText(System* system, Style* style, const Rect* bounds,
                    const Rect* clip, RenderContext* context,
                    Data* data, int elementIndex)
{
    if (!data) return;
    // A node with no style of its own falls back to the System's default.
    if (!style) style = static_cast<Style*>(system->getDefaultStyleObject());
    style->drawText(system, data, elementIndex, bounds, clip, context);
}

#if defined(_M_IX86)
static_assert(sizeof(TextNode) == 16, "native TextNode storage");
static_assert(sizeof(BfTextNode) == 24, "native BfTextNode storage");
static_assert(sizeof(ClassTypeDescriptor<BfTextNode, Node>) == 16, "BfTextNode metadata");
#endif
} }
#endif
