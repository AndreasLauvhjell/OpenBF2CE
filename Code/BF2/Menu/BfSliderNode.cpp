#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// BfSliderNode: BF2.exe primary 0x00939CF0; source placement [INFERRED].
#include "BfSliderNode.h"
#if !DEDICATED
#include "../External/BFMeme/Data.h"
#include "../External/BFMeme/NodeState.h"
#include "../External/BFMeme/SliderNodeMath.h"
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include "../IO/Input/Input.h"
#include "../Math/PortableX87.h"
namespace dice { namespace hfe { namespace io { extern IBase* inputDeviceManager; } } }
namespace dice { namespace meme {
using namespace bf2x87;
namespace {
Real span(float minimum, float maximum)
{ return maximum < minimum ? sub(wide(minimum), wide(maximum)) : sub(wide(maximum), wide(minimum)); }
Real thumbWidth(float minimum, float maximum, float count, float width)
{ return mul(div(wide(count), span(minimum, maximum)), wide(width)); }
// BF2.exe 0x0074DBA0: compare the unspilled far edge, narrow only on assignment.
void clampPoint(float point[2], const Rect* bounds)
{
    if (point[0] < bounds->x) point[0] = bounds->x;
    else {
        const Real right = add(wide(bounds->width), wide(bounds->x));
        if (right < wide(point[0])) point[0] = store(right);
    }
    if (point[1] < bounds->y) point[1] = bounds->y;
    else {
        const Real bottom = add(wide(bounds->height), wide(bounds->y));
        if (bottom < wide(point[1])) point[1] = store(bottom);
    }
}
}
// BF2.exe 0x007D4510
BfSliderNode::BfSliderNode()
    : SliderNode(), m_grabOffset(0), m_thumbOffset(0), m_minimum(0), m_maximum(1),
      m_thumbSpan(1), m_data(nullptr), m_child1(nullptr), m_state{1, 1}, m_releaseTimer(0) {}
// BF2.exe 0x007D44D0
TypeDescriptor* BfSliderNode::getClassType()
{
    // Descriptor 0x00939BC8: BF2.exe 0x007D3ED0 getBaseType;
    // BF2.exe 0x007D4B80 create; BF2.exe 0x007D3EA0 addInstance;
    // BF2.exe 0x007D3EB0 removeInstance; BF2.exe 0x007D3EC0 getInstanceCount.
    static ClassTypeDescriptor<BfSliderNode, SliderNode> type("dice::meme::BfSliderNode");
    return &type;
}
// BF2.exe 0x007D44D0
TypeDescriptor* BfSliderNode::getType() { return getClassType(); }
// BF2.exe 0x007D4550
unsigned int BfSliderNode::getObjectSize() { return sizeof(BfSliderNode); }
namespace {
// BF2.exe 0x0086D240
TypeDescriptor* const registeredBfSliderNodeType = BfSliderNode::getClassType();
}
// BF2.exe 0x007D3BB0
Node*& BfSliderNode::getChild(int index) { return index == 1 ? m_child1 : m_next; }
// BF2.exe 0x007D3BD0
void BfSliderNode::setChild(int index, Node* child)
{
    if (index == 0) { m_next = child; return; }
    if (index == 1) m_child1 = child;
}
// BF2.exe 0x007D3C00
bool BfSliderNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamNode0x84(system, m_child1, "Cursor node", nullptr)) return false;
    if (!stream->streamData(system, m_data, "Data", nullptr)) return false;
    if (!stream->streamFloat(&m_minimum, "Minimum value")) return false;
    if (!stream->streamFloat(&m_maximum, "Maximum value")) return false;
    return stream->streamFloat(&m_thumbSpan, "Number visible") != false;
}
// BF2.exe 0x007D3CA0
void BfSliderNode::syncFromData(System* system, const float* width)
{
    Data* const data = m_data;
    if (!data) return;
    const Real thumb = thumbWidth(m_minimum, m_maximum, m_thumbSpan, *width);
    const float scale = store(div(sub(wide(*width), thumb), sub(wide(m_maximum), wide(m_minimum))));
    const float value = data->getFloat(system);
    m_thumbOffset = store(mul(sub(wide(value), wide(m_minimum)), wide(scale)));
}
// BF2.exe 0x007D4560
void BfSliderNode::visitChildren(System* system, NodeState* state, const Rect* bounds, NodeVisitor* visitor)
{
    Rect thumb = *bounds;
    thumb.x = store(add(wide(bounds->x), wide(m_thumbOffset)));
    thumb.width = store(thumbWidth(m_minimum, m_maximum, m_thumbSpan, thumb.width));
    visitor->traverse0x08(system, m_child1, &thumb, &m_state);
    visitor->visit(system, m_next, bounds, state);
}
// BF2.exe 0x007D45F0
void BfSliderNode::paint(System* system, const NodeState* state, const Rect* bounds,
                         const Rect* clip, RenderContext* context)
{
    if (m_child1) {
        Rect thumb = *bounds;
        thumb.x = store(add(wide(bounds->x), wide(m_thumbOffset)));
        thumb.width = store(thumbWidth(m_minimum, m_maximum, m_thumbSpan, thumb.width));
        if (context->effect) {
            RenderContext nested{context, nullptr, context->field08, context->field0c,
                                 context->field10, store(decoded(m_state.current)), 1};
            nested.field10 = slider::stateRate(m_state);
            m_child1->paint(system, &m_state, &thumb, clip, &nested);
        } else m_child1->paint(system, &m_state, &thumb, clip, context);
    }
    Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x007D4700
bool BfSliderNode::update(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    Rect thumb = *bounds;
    thumb.x = store(add(wide(bounds->x), wide(m_thumbOffset)));
    thumb.width = store(thumbWidth(m_minimum, m_maximum, m_thumbSpan, thumb.width));
    bool inside = false;
    if (state->target < 0) {
        const float* pointer = system->getPointerPosition();
        inside = !(pointer[0] < thumb.x) && !(pointer[1] < thumb.y)
            && !(add(wide(thumb.width), wide(thumb.x)) < wide(pointer[0]))
            && !(add(wide(thumb.height), wide(thumb.y)) < wide(pointer[1]));
    }
    const bool enabled = !(decoded(state->target) < wide(1));
    updateNodeState(&m_state, system, this, m_child1, &thumb, delta, inside, enabled);
    if (m_child1 && !m_child1->update(system, &m_state, &thumb, delta)) return false;
    return Node::update(system, state, bounds, delta);
}
// BF2.exe 0x007D3F10
bool BfSliderNode::updateSelf(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    if (!m_data) return true;
    if (slider::pressHeld(state, system)) {
        const float* pointer = system->getPointerPosition();
        float position[2]{pointer[0], pointer[1]};
        clampPoint(position, bounds);
        position[0] = store(sub(wide(position[0]), wide(bounds->x)));
        const Real thumb = thumbWidth(m_minimum, m_maximum, m_thumbSpan, bounds->width);
        const Real offset = sub(wide(position[0]), wide(m_grabOffset));
        m_thumbOffset = store(offset);
        if (offset < wide(0)) m_thumbOffset = 0;
        const Real limit = sub(wide(bounds->width), thumb);
        if (limit <= wide(m_thumbOffset)) m_thumbOffset = store(limit);
        const float value = store(add(div(wide(m_thumbOffset),
            div(sub(wide(bounds->width), thumb), sub(wide(m_maximum), wide(m_minimum)))), wide(m_minimum)));
        m_data->setFloat(system, value);
    } else syncFromData(system, &bounds->width);
    const float sampled = m_data->getFloat(system);
    float value = sampled;
    if (wide(sampled) > wide(m_maximum)) value = m_maximum;
    if (value < m_minimum) value = m_minimum;
    m_data->setFloat(system, value);
    if (slider::pressHeld(state, system)) {
        const Real elapsed = add(wide(delta), wide(m_releaseTimer));
        m_releaseTimer = store(elapsed);
        if (elapsed > wide(0.25f)) {
            hfe::io::IInputDevice* mouse = static_cast<hfe::io::IInputDeviceManager*>(
                hfe::io::inputDeviceManager)->getInputDevice(hfe::io::IDFMouse);
            if (mouse && !static_cast<hfe::io::IAdvancedInputDevice*>(mouse)->buttonDown(hfe::io::IDButton_0)
                && system->getLockCount() > 0)
                onEvent3(system, bounds, state, 1, 1);
            m_releaseTimer = 0;
        }
    }
    return true;
}
// BF2.exe 0x007D40A0, shared by BfFixedSliderNode.
bool BfSliderNode::onEvent1(System* system, const Rect* bounds, const NodeState* state,
                            int first, int, int second)
{
    if (slider::pressHeld(state, system) || first != 1 || second != 1) return false;
    system->lockPointer();
    const Real position = sub(wide(system->getPointerPosition()[0]), wide(bounds->x));
    const float local = store(position);
    const float grab = store(sub(position, wide(m_thumbOffset)));
    m_grabOffset = grab;
    const float page = store(thumbWidth(m_minimum, m_maximum, m_thumbSpan, bounds->width));
    if (grab < wide(0)) {
        do {
            const Real offset = sub(wide(m_thumbOffset), wide(page));
            m_thumbOffset = store(offset);
            m_grabOffset = store(add(wide(page), wide(m_grabOffset)));
            if (offset < wide(0)) { m_grabOffset = local; m_thumbOffset = 0; }
        } while (m_grabOffset < 0);
    }
    while (m_grabOffset > page) {
        const Real offset = add(wide(page), wide(m_thumbOffset));
        m_thumbOffset = store(offset);
        m_grabOffset = store(sub(wide(m_grabOffset), wide(page)));
        if (add(wide(page), offset) >= wide(bounds->width)) {
            const Real limit = sub(wide(bounds->width), wide(page));
            m_thumbOffset = store(limit);
            m_grabOffset = store(sub(wide(local), limit));
        }
    }
    updateSelf(system, state, bounds, 0);
    return true;
}
// BF2.exe 0x007D41D0, both +78 and +7C.
bool BfSliderNode::onEvent2(System* system, const Rect* bounds, const NodeState*, int first, int)
{
    if (first == 1 && system->getLockCount() > 0) {
        system->unlockPointer();
        syncFromData(system, &bounds->width);
    }
    return false;
}
// BF2.exe 0x007D41D0
bool BfSliderNode::onEvent3(System* system, const Rect* bounds, const NodeState* state, int first, int index)
{ return BfSliderNode::onEvent2(system, bounds, state, first, index); }
#if defined(_M_IX86)
static_assert(sizeof(BfSliderNode) == 84, "client BfSliderNode storage");
#endif
} }
#endif
