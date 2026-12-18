#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Menu button behavior from BF2.exe; source placement [INFERRED].
#include "BfButtonNode.h"
#if !DEDICATED
#include "../External/BFMeme/Action.h"
#include "../External/BFMeme/Data.h"
#include "../External/BFMeme/Effect.h"
#include "../External/BFMeme/Quad.h"
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/System.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include "../Platform/X87Compat.h"
namespace dice { namespace meme {
namespace {
// The repeated ordered, strict-edge predicate in 0x007D2290/0x007D2310 and derivatives.
bool insideButton(System* system, const Rect* bounds, float width, float height)
{
    using namespace bf2x87;
    const float* pointer = system->getPointerPosition();
    const float x = pointer[0], y = pointer[1];
    return x > bounds->x && wide(x) < add(wide(width), wide(bounds->x))
        && y > bounds->y && add(wide(height), wide(bounds->y)) > wide(y);
}
}
// BF2.exe 0x007D2B90: factory inlines construction.
BfButtonNode::BfButtonNode()
    : Node(), m_picture(0), m_overPicture(0), m_currentPicture(0), m_action(nullptr), m_width(20), m_height(20) {}
// BF2.exe 0x007D2E00
TypeDescriptor* BfButtonNode::getClassType()
{
    // Descriptor 0x00939600: BF2.exe 0x007D2B90 create;
    // BF2.exe 0x007D2BE0 addInstance; BF2.exe 0x007D2BF0 removeInstance;
    // BF2.exe 0x007D2C00 getInstanceCount; 0x008375E0 names Node as metadata base.
    static ClassTypeDescriptor<BfButtonNode, Node> type("dice::meme::BfButtonNode");
    return &type;
}
// BF2.exe 0x007D2E00
TypeDescriptor* BfButtonNode::getType() { return getClassType(); }
// BF2.exe 0x007CE1E0
unsigned int BfButtonNode::getObjectSize() { return sizeof(BfButtonNode); }
// BF2.exe 0x007D21F0
bool BfButtonNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamTexture(system, &m_picture, "Picture")) return false;
    if (!stream->streamTexture(system, &m_overPicture, "Mouse over picture")) return false;
    if (!stream->streamAction(system, m_action, "Action", nullptr)) return false;
    if (!stream->streamFloat(&m_width, "Width")) return false;
    return stream->streamFloat(&m_height, "Height") != false;
}
// BF2.exe 0x007D2290
bool BfButtonNode::updateSelf(System* system, const NodeState*, const Rect* bounds, float)
{
    if (!m_currentPicture) m_currentPicture = m_picture;
    if (insideButton(system, bounds, m_width, m_height)) { m_currentPicture = m_overPicture; return true; }
    m_currentPicture = m_picture;
    return true;
}
// BF2.exe 0x007D2310
bool BfButtonNode::onEvent1(System* system, const Rect* bounds, const NodeState* state, int first, int index, int second)
{
    if (m_action) {
        if (first == 1 && insideButton(system, bounds, m_width, m_height)) {
            NodeInputEvent event{1, 0, 0, 0, 0};
            m_action->execute(system, bounds, state, &event);
        }
        Node::onEvent1(system, bounds, state, first, index, second);
    }
    return true;
}
// BF2.exe 0x007D2CB0
void BfButtonNode::paintSelf(System* system, const NodeState*, const Rect* bounds, const Rect* clip, RenderContext* context)
{
    if (m_currentPicture) { Quad quad(bounds, clip); drawContextTexture(context, system, m_currentPicture, &quad); }
}
// BF2.exe 0x007D23E0
BfNavigationButtonNode::BfNavigationButtonNode()
    : BfButtonNode(), m_picture(0), m_overPicture(0), m_clickedPicture(0), m_currentPicture(0),
      m_action(nullptr), m_width(20), m_height(20), m_overButton(false), m_index(0),
      m_overIndex(nullptr), m_clickedIndex(nullptr), m_overActive(nullptr), m_field50(false),
      m_inside(false), m_status(0), m_wasOver(false) {}
// BF2.exe 0x007D2E40
TypeDescriptor* BfNavigationButtonNode::getClassType()
{
    // Descriptor 0x00939620: BF2.exe 0x007D2C10 create;
    // BF2.exe 0x007D2C30 addInstance; BF2.exe 0x007D2C40 removeInstance;
    // BF2.exe 0x007D2C50 getInstanceCount.
    static ClassTypeDescriptor<BfNavigationButtonNode, BfButtonNode> type("dice::meme::BfNavigationButtonNode");
    return &type;
}
// BF2.exe 0x007D2E40
TypeDescriptor* BfNavigationButtonNode::getType() { return getClassType(); }
// BF2.exe 0x007CDC60
unsigned int BfNavigationButtonNode::getObjectSize() { return sizeof(BfNavigationButtonNode); }
// BF2.exe 0x007D2440
bool BfNavigationButtonNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamTexture(system, &m_picture, "Picture")) return false;
    if (!stream->streamTexture(system, &m_overPicture, "Mouse over picture")) return false;
    if (!stream->streamTexture(system, &m_clickedPicture, "Clicked picture")) return false;
    if (!stream->streamAction(system, m_action, "Action", nullptr)) return false;
    if (!stream->streamBool(&m_overButton, "MouseOver button")) return false;
    if (!stream->streamInt(&m_index, "Index")) return false;
    if (!stream->streamData(system, m_overIndex, "Current mouseover index", nullptr)) return false;
    if (!stream->streamData(system, m_clickedIndex, "Current clicked index", nullptr)) return false;
    if (!stream->streamData(system, m_overActive, "MouseOver active", nullptr)) return false;
    if (!stream->streamFloat(&m_width, "Width")) return false;
    return stream->streamFloat(&m_height, "Height") != false;
}
// BF2.exe 0x007D2570
bool BfNavigationButtonNode::updateSelf(System* system, const NodeState*, const Rect* bounds, float)
{
    using namespace bf2x87;
    if (!m_currentPicture) m_currentPicture = m_picture;
    if (insideButton(system, bounds, m_width, m_height)) {
        m_inside = true;
        if (m_overActive) m_overActive->setFloat(system, 1);
        if (m_overIndex) m_overIndex->setFloat(system, store(wide(m_index)));
        m_wasOver = true;
        m_currentPicture = m_overPicture;
    } else {
        m_inside = false;
        if (m_overActive) m_overActive->setFloat(system, 0);
        if (m_overIndex && m_wasOver) {
            const float value = m_overIndex->getFloat(system);
            if (wideExact(m_index) == wideExact(value)) m_overIndex->setFloat(system, 0);
        }
        m_wasOver = false;
        m_currentPicture = m_picture;
    }
    if (m_overIndex && m_overActive) {
        const float value = m_overIndex->getFloat(system);
        if (m_index == toIntTruncate(wide(value))) {
            if (m_overButton) { m_currentPicture = m_overPicture; m_status = 2; m_wasOver = false; }
            else m_status = 1;
        } else m_status = 0;
    }
    if (m_clickedIndex) {
        const float value = m_clickedIndex->getFloat(system);
        if (m_index == toIntTruncate(wide(value))) {
            if (!m_overButton) { m_currentPicture = m_clickedPicture; m_status = 3; return true; }
            m_status = 1;
            return true;
        }
        if (m_status != 2) { m_status = 0; return true; }
    }
    return true;
}
// BF2.exe 0x007D2730
bool BfNavigationButtonNode::onEvent1(System* system, const Rect* bounds, const NodeState* state, int first, int index, int second)
{
    using namespace bf2x87;
    // The pointer is read even for the forwarding arm.
    const float* pointer = system->getPointerPosition();
    const float x = pointer[0], y = pointer[1];
    if (first != 1) { BfButtonNode::onEvent1(system, bounds, state, first, index, second); return false; }
    if (x > bounds->x && wide(x) < add(wide(m_width), wide(bounds->x)) && y > bounds->y
        && add(wide(m_height), wide(bounds->y)) > wide(y)) {
        if (m_clickedIndex) {
            const int selected = m_index;
            const float value = m_clickedIndex->getFloat(system);
            if (toIntTruncate(wide(value)) == selected) {
                if (m_clickedIndex) return true;
            } else m_clickedIndex->setFloat(system, store(wide(selected)));
        }
        if (m_action) {
            NodeInputEvent event{1, 0, 0, 0, 0};
            m_action->execute(system, bounds, state, &event);
            return true;
        }
    }
    return true;
}
// BF2.exe 0x007D2D00
void BfNavigationButtonNode::paintSelf(System* system, const NodeState*, const Rect* bounds, const Rect* clip, RenderContext* context)
{
    if (!m_currentPicture) return;
    if (m_overButton) {
        if ((m_inside || m_status == 2) && m_status != 1) {
            Quad quad(bounds, clip); drawContextTexture(context, system, m_currentPicture, &quad); return;
        }
        if (m_overButton) return;
    }
    if ((!m_inside && m_status == 0) || m_status == 3) {
        Quad quad(bounds, clip); drawContextTexture(context, system, m_currentPicture, &quad);
    }
}
// BF2.exe 0x007D2870
BfSelectButtonNode::BfSelectButtonNode()
    : BfButtonNode(), m_picture(0), m_overPicture(0), m_clickedPicture(0), m_currentPicture(0),
      m_action(nullptr), m_width(20), m_height(20), m_index(0), m_clickedIndex(nullptr), m_field44(false) {}
// BF2.exe 0x007D2E80
TypeDescriptor* BfSelectButtonNode::getClassType()
{
    // Descriptor 0x00939640: BF2.exe 0x007D2C60 create;
    // BF2.exe 0x007D2C80 addInstance; BF2.exe 0x007D2C90 removeInstance;
    // BF2.exe 0x007D2CA0 getInstanceCount.
    static ClassTypeDescriptor<BfSelectButtonNode, BfButtonNode> type("dice::meme::BfSelectButtonNode");
    return &type;
}
// BF2.exe 0x007D2E80
TypeDescriptor* BfSelectButtonNode::getType() { return getClassType(); }
// BF2.exe 0x007CBD90
unsigned int BfSelectButtonNode::getObjectSize() { return sizeof(BfSelectButtonNode); }
// BF2.exe 0x007D28C0
bool BfSelectButtonNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamTexture(system, &m_picture, "Picture")) return false;
    if (!stream->streamTexture(system, &m_overPicture, "Mouse over picture")) return false;
    if (!stream->streamTexture(system, &m_clickedPicture, "Clicked picture")) return false;
    if (!stream->streamAction(system, m_action, "Action", nullptr)) return false;
    if (!stream->streamInt(&m_index, "Index")) return false;
    if (!stream->streamData(system, m_clickedIndex, "Current clicked index", nullptr)) return false;
    if (!stream->streamFloat(&m_width, "Width")) return false;
    return stream->streamFloat(&m_height, "Height") != false;
}
// BF2.exe 0x007D29A0
bool BfSelectButtonNode::updateSelf(System* system, const NodeState*, const Rect* bounds, float)
{
    using namespace bf2x87;
    if (!m_currentPicture) m_currentPicture = m_picture;
    if (m_clickedIndex) {
        const float value = m_clickedIndex->getFloat(system);
        if (m_index == toIntTruncate(wide(value))) { m_currentPicture = m_clickedPicture; return true; }
    }
    if (insideButton(system, bounds, m_width, m_height)) {
        m_currentPicture = m_overPicture; m_inside = true; return true;
    }
    m_inside = false; m_currentPicture = m_picture;
    return true;
}
// BF2.exe 0x007D2A70
bool BfSelectButtonNode::onEvent1(System* system, const Rect* bounds, const NodeState* state, int first, int, int)
{
    using namespace bf2x87;
    const float* pointer = system->getPointerPosition();
    const float x = pointer[0], y = pointer[1];
    if (first != 1) return true;
    if (x > bounds->x && wide(x) < add(wide(m_width), wide(bounds->x)) && y > bounds->y
        && add(wide(m_height), wide(bounds->y)) > wide(y)) {
        if (m_clickedIndex) {
            const int selected = m_index;
            const float value = m_clickedIndex->getFloat(system);
            if (toIntTruncate(wide(value)) == selected) {
                if (m_clickedIndex) return true;
            } else m_clickedIndex->setFloat(system, store(wide(selected)));
        }
        if (m_action) {
            NodeInputEvent event{1, 0, 0, 0, 0};
            m_action->execute(system, bounds, state, &event);
            return true;
        }
    }
    return true;
}
// BF2.exe 0x007D2DB0
void BfSelectButtonNode::paintSelf(System* system, const NodeState*, const Rect* bounds, const Rect* clip, RenderContext* context)
{
    if (m_currentPicture) { Quad quad(bounds, clip); drawContextTexture(context, system, m_currentPicture, &quad); }
}
namespace {
// BF2.exe 0x0086D090
TypeDescriptor* const registeredBfButtonNodeType = BfButtonNode::getClassType();
// BF2.exe 0x0086D0D0
TypeDescriptor* const registeredBfNavigationButtonNodeType = BfNavigationButtonNode::getClassType();
// BF2.exe 0x0086D120
TypeDescriptor* const registeredBfSelectButtonNodeType = BfSelectButtonNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(BfButtonNode) == 32, "client BfButtonNode storage");
static_assert(sizeof(BfNavigationButtonNode) == 92, "client BfNavigationButtonNode storage");
static_assert(sizeof(BfSelectButtonNode) == 72, "client BfSelectButtonNode storage");
#endif
} }
#endif
