// [INFERRED] source placement beside NameNode. BF2.exe tables 94E370 and 94E43C/94E448.
#include "PathNode.h"
#if !DEDICATED
#include "Stream.h"
#include "System.h"
#include "NodeState.h"
#include "InputNodeVisitors.h"
#include "TypeDescriptor.h"
#include <cmath>
#include <new>
#if !defined(_MSC_VER) || !defined(_M_IX86)
#include "../../Platform/X87Compat.h"
#endif
namespace dice { namespace meme {
namespace {
// Native arithmetic uses the port's existing x87 policy; every path keeps the
// retail binary32 stores and the instruction order.
// MSVC x64 currently computes intermediates in binary64 on this branch; the
// separate fix/x64-client-binary32 policy change has not been merged here.
float advance(float value, float delta, float rate)
{
#if !defined(_MSC_VER) || !defined(_M_IX86)
    return bf2x87::store(bf2x87::add(bf2x87::mul(bf2x87::wide(delta), bf2x87::wide(rate)),
                                  bf2x87::wide(value)));
#else
    float result;
    __asm {
        fld delta
        fmul rate
        fadd value
        fstp result
    }
    return result;
#endif
}
double decoded(float value)
{ return value < 0.0f ? -(static_cast<double>(value) + 1.0) : value; }
float fadeAlpha(float alpha, float progress, bool outgoing)
{
#if !defined(_MSC_VER) || !defined(_M_IX86)
    const auto product = bf2x87::mul(bf2x87::wide(alpha), bf2x87::wide(progress));
    return bf2x87::store(outgoing ? bf2x87::sub(bf2x87::wide(1.0f), product) : product);
#else
    float result;
    if (outgoing) {
        const float one = 1.0f;
        __asm {
            fld alpha
            fmul progress
            fsubr one
            fstp result
        }
    } else {
        __asm {
            fld alpha
            fmul progress
            fstp result
        }
    }
    return result;
#endif
}

// The two complete three-slot visitors borrow both the node reference and state.
// [INFERRED] Class name; the visitor body and state operations are attested.
class BeginPathVisitor : public NodeVisitor
{
public:
    BeginPathVisitor() : NodeVisitor(0) {}
    // BF2.exe 0x008363C0.
    void visit(System* system, Node*& node, const Rect* rect, NodeState* state) override
    {
        if (!node) return;
        if (decoded(state->target) == 2.0 || decoded(state->target) == 3.0)
            state->target = 1.0f;
        node->visitChildren(system, state, rect, this);
    }
};
// [INFERRED] Class name; the visitor body and state operations are attested.
class EndPathVisitor : public NodeVisitor
{
public:
    EndPathVisitor() : NodeVisitor(0) {}
    // BF2.exe 0x00836450.
    void visit(System* system, Node*& node, const Rect* rect, NodeState* state) override
    {
        if (!node) return;
        const double target = decoded(state->target);
        const float current = static_cast<float>(decoded(state->current));
        if (target == 2.0 || target == 3.0) {
            state->target = 1.0f;
            // BF2.exe 0x8364FB..0x83651F writes this arm's constants inline;
            // setCurrent retains the same negative flag and x87 comparison.
            // Only the second arm has an out-of-line call in the image.
            state->setCurrent(1.0f);
        } else if (target == 1.0 && current != 1.0f) {
            state->setCurrent(1.0f);
        }
        node->visitChildren(system, state, rect, this);
    }
};
void event(int type, System* system, Node*& node, const Rect* rect, NodeState* state)
{
    const NodeInputEvent input = {type, 0, 0.0f, 0.0f, 0};
    visitNodeEvent(input, system, node, rect, state);
}
}

// BF2.exe 0x00836540.
PathNode::PathNode() : NameNode(nullptr), m_requested(nullptr), m_outgoing(nullptr),
    m_activeState{1.0f, 1.0f}, m_outgoingState{1.0f, 1.0f}, m_inProgress(0.0f),
    m_activateRate(0.0f), m_inRate(0.0f), m_outProgress(0.0f),
    m_deactivateRate(0.0f), m_outRate(0.0f), m_outgoingFirst(true) {}

// BF2.exe 0x00837560.
TypeDescriptor* PathNode::getClassType()
{
    // [RETIRE-WHEN: node-native-prefix-publication] Replace this prefix publication
    // after the full typed Node interface and descriptor path are validated.
    // Unknown slots stop at their known callers; the retail factory is 836C40.
    // BF2.exe 0x00836C60 addInstance; BF2.exe 0x00836C70 removeInstance;
    // BF2.exe 0x00836C80 getInstanceCount.
    // BF2.exe 0x00836C30 getBaseType; tail jump to NameNode::getClassType at 0x008376F0.
    // BF2.exe 0x00836C40 create; alloc40/null refusal, PathNode constructor 0x00836540.
    static ClassTypeDescriptor<PathNode, NameNode> type("dice::meme::PathNode");
    return &type;
}
// BF2.exe 0x00837560 is shared by the type getter and descriptor accessor.
TypeDescriptor* PathNode::getType() { return getClassType(); }
// BF2.exe 0x005A59E0, shared constant-size body.
unsigned int PathNode::getObjectSize() { return sizeof(PathNode); }
// BF2.exe 0x00659990, shared member-address body; PathNode table +60.
NodeState* PathNode::getState() { return &m_activeState; }
namespace {
TypeDescriptor* const registeredPathNodeType = PathNode::getClassType();
}

// BF2.exe 0x00836590.
void PathNode::setChild(int, Node* node)
{ m_next = m_requested = node; m_outgoing = nullptr; }
// BF2.exe 0x008365B0.
TypeDescriptor* PathNode::getChildType(int) { return NameNode::getClassType(); }

// BF2.exe 0x008365C0.
bool PathNode::changePath(Node* node, float inTime, float outTime, float activateTime,
                          float deactivateTime, bool outgoingFirst)
{
    if (node != m_requested) {
        m_requested = node;
        m_activateRate = activateTime != 0.0f ? static_cast<float>(1.0 / std::fabs(static_cast<double>(activateTime))) : 0.0f;
        m_inRate = inTime != 0.0f ? static_cast<float>(1.0 / std::fabs(static_cast<double>(inTime))) : 0.0f;
        m_deactivateRate = deactivateTime != 0.0f ? static_cast<float>(1.0 / std::fabs(static_cast<double>(deactivateTime))) : 0.0f;
        m_outRate = outTime != 0.0f ? static_cast<float>(1.0 / std::fabs(static_cast<double>(outTime))) : 0.0f;
        m_outgoingFirst = outgoingFirst;
    }
    return true;
}

// BF2.exe 0x00836680.
void PathNode::visitChildren(System* system, NodeState*, const Rect* rect, NodeVisitor* visitor)
{
    switch (visitor->getMode()) {
    case 0:
        visitor->visit(system, m_outgoing, rect, &m_outgoingState);
        visitor->visit(system, m_next, rect, &m_activeState);
        break;
    case 1: visitor->visit(system, m_next, rect, &m_activeState); break;
    case 2: visitor->visit(system, m_outgoing, rect, &m_outgoingState); break;
    }
}

// BF2.exe 0x00836710.
void PathNode::paint(System* system, const NodeState*, const Rect* bounds,
                      const Rect* clip, RenderContext* context)
{
    const auto outgoing = [&]() {
        if (!m_outgoing) return;
        if (m_outProgress > 0.0f) {
            RenderContext fade = {context, nullptr, -1.0f,
                fadeAlpha(context->field0c, m_outProgress, true),
                context->field10, context->field14, 1.0f};
            m_outgoing->paint(system, &m_outgoingState, bounds, clip, &fade);
        } else m_outgoing->paint(system, &m_outgoingState, bounds, clip, context);
    };
    const auto active = [&]() {
        if (m_requested != m_next) {
            Node::paint(system, &m_activeState, bounds, clip, context);
        } else if (m_inProgress > 0.0f) {
            if (m_inProgress < 1.0f) {
                RenderContext fade = {context, nullptr,
                    context->field08 < 0.0f ? context->field08 : 1.0f,
                    fadeAlpha(context->field0c, m_inProgress, false),
                    context->field10, context->field14, 1.0f};
                Node::paint(system, &m_activeState, bounds, clip, &fade);
            } else Node::paint(system, &m_activeState, bounds, clip, context);
        }
    };
    if (m_outgoingFirst) { outgoing(); active(); }
    else { active(); outgoing(); }
}

// BF2.exe 0x00836980.
bool PathNode::visit0x34(System* system, Stream* stream)
{
    if (!NameNode::visit0x34(system, stream)) return false;
    m_activateRate = m_inRate = m_deactivateRate = m_outRate = 0.0f;
    m_requested = m_next;
    m_inProgress = m_outProgress = 1.0f;
    return true;
}
// BF2.exe 0x008369D0.
bool PathNode::visit0x2c(System* system, Stream* stream)
{
    if (!NameNode::visit0x2c(system, stream)) return false;
    if (m_requested == m_next) return true;
    return stream->streamNode(system, m_requested, "In node", NameNode::getClassType());
}
// BF2.exe 0x00836A30.
bool PathNode::visit0x3c(System* system, Stream* stream)
{
    if (!NameNode::visit0x3c(system, stream)) return false;
    return stream->streamNode(system, m_requested, "In node", NameNode::getClassType());
}
// BF2.exe 0x00836A80.
bool PathNode::resetTransition()
{
    m_next = m_requested;
    m_activateRate = m_inRate = m_deactivateRate = m_outRate = 0.0f;
    m_inProgress = m_outProgress = 1.0f;
    return false;
}

// BF2.exe 0x00836D10.
bool PathNode::update(System* system, const NodeState* state, const Rect* rect, float delta)
{
    if (m_requested != m_next) {
        if (m_next) {
            if (m_outgoing) {
                if (m_outProgress < -1.0f) event(18, system, m_outgoing, rect, &m_activeState);
                if (m_outProgress < 0.0f) {
                    systemPrintf(system, "onPreHide cleanup\r\n");
                    event(15, system, m_outgoing, rect, &m_activeState);
                }
                if (m_outProgress < 1.0f) event(16, system, m_outgoing, rect, &m_activeState);
                EndPathVisitor visitor;
                visitor.traverse(system, m_outgoing, rect, &m_outgoingState);
            }
            if (m_inProgress < -1.0f) event(17, system, m_next, rect, &m_activeState);
            if (m_inProgress < 0.0f) event(13, system, m_next, rect, &m_activeState);
            if (m_inProgress < 1.0f) event(14, system, m_next, rect, &m_activeState);
            m_outProgress = -2.0f;
            m_outgoing = m_next;
            m_outgoingState = m_activeState;
            m_outgoingState.target = 1.0f;
        }
        m_inProgress = m_requested ? -2.0f : 1.0f;
        m_activeState.current = m_activeState.current < 0.0f ? -2.0f : 1.0f;
        m_next = m_requested;
    }
    if (m_outProgress < 1.0f) {
        float previous = m_outProgress;
        if (m_outProgress < 0.0f) {
            if (m_outProgress < -1.0f) {
                BeginPathVisitor visitor;
                visitor.traverse(system, m_outgoing, rect, &m_outgoingState);
                m_outProgress = -1.0f;
                event(18, system, m_outgoing, rect, &m_activeState);
            }
            if (m_deactivateRate != 0.0f) m_outProgress = advance(m_outProgress, delta, m_deactivateRate);
            else m_outProgress = previous = 0.0f;
            if (m_outProgress >= 0.0f) event(15, system, m_outgoing, rect, &m_activeState);
        }
        if (previous >= 0.0f) {
            if (m_outRate != 0.0f) m_outProgress = advance(m_outProgress, delta, m_outRate);
            else m_outProgress = 1.0f;
            if (m_outProgress >= 1.0f) {
                EndPathVisitor visitor;
                visitor.traverse(system, m_outgoing, rect, &m_outgoingState);
                event(16, system, m_outgoing, rect, &m_activeState);
                m_outgoing = nullptr;
            }
        }
    }
    if (m_inProgress < 1.0f) {
        float previous = m_inProgress;
        if (m_inProgress < 0.0f) {
            if (m_inProgress < -1.0f) {
                m_inProgress = -1.0f;
                event(17, system, m_next, rect, &m_activeState);
            }
            if (m_activateRate != 0.0f) m_inProgress = advance(m_inProgress, delta, m_activateRate);
            else m_inProgress = previous = 0.0f;
            if (m_inProgress >= 0.0f) event(13, system, m_next, rect, &m_activeState);
        }
        if (previous >= 0.0f) {
            if (m_inRate != 0.0f) m_inProgress = advance(m_inProgress, delta, m_inRate);
            else m_inProgress = 1.0f;
            if (m_inProgress >= 1.0f) event(14, system, m_next, rect, &m_activeState);
        }
    }
    updateNodeState(&m_activeState, system, this, m_next, rect, delta,
                    state->target < 0.0f, !(decoded(state->target) < 1.0));
    if (m_outgoing) {
        updateNodeState(&m_outgoingState, system, m_outgoing, m_next, rect, delta,
                        false, !(decoded(m_activeState.target) < 1.0));
        if (!m_outgoing->update(system, &m_outgoingState, rect, delta)) return false;
    }
    return !m_next || m_next->update(system, &m_activeState, rect, delta);
}

// BF2.exe 0x00836B30; the inlined base initialization matches 836540.
StackPathNode::StackPathNode() : m_stack(nullptr) {}
// BF2.exe 0x00836AB0, recursive next-link destruction; node is borrowed.
StackPathNode::Entry::~Entry() { delete next; }
// BF2.exe 0x00837430, followed by the NameNode destructor.
StackPathNode::~StackPathNode() { delete m_stack; m_stack = nullptr; }
// BF2.exe 0x00837520; descriptor 94E554, parent getter 837560, factory 836C90.
TypeDescriptor* StackPathNode::getClassType()
{
    // [RETIRE-WHEN: node-native-prefix-publication] Same prefix-only publication
    // as PathNode; unresolved inherited Node slots still stop at their callers.
    // BF2.exe 0x00836CB0 addInstance; BF2.exe 0x00836CC0 removeInstance;
    // BF2.exe 0x00836CD0 getInstanceCount.
    // BF2.exe 0x00836C90 create; alloc44/null refusal, StackPathNode constructor 0x00836B30.
    static ClassTypeDescriptor<StackPathNode, PathNode> type("dice::meme::StackPathNode");
    return &type;
}
TypeDescriptor* StackPathNode::getType() { return getClassType(); }
// BF2.exe 0x00835520, shared constant 44h body.
unsigned int StackPathNode::getObjectSize() { return sizeof(StackPathNode); }
namespace { TypeDescriptor* const registeredStackPathNodeType = StackPathNode::getClassType(); }

// BF2.exe 0x00836B80.
bool StackPathNode::changePath(Node* node, float in, float out, float activate,
                                float deactivate, bool outgoingFirst)
{
    delete m_stack;
    m_stack = nullptr;
    return PathNode::changePath(node, in, out, activate, deactivate, outgoingFirst);
}
// BF2.exe 0x00836AE0. Caller 836BF7 supplies System in ECX and &m_stack
// in EDX; the first argument is unused. Entry owns next but borrows node.
void __fastcall StackPathNode::pushEntry(System*, Entry** stack, Node* node)
{
    if (node && (!*stack || node != (*stack)->node)) {
        Entry* entry = new Entry{node, nullptr};
        // Retail's null allocation path also dereferences the failed allocation.
        entry->next = *stack;
        *stack = entry;
    }
}
// BF2.exe 0x00836BE0.
bool StackPathNode::pushPath(System* system, Node* node, float in, float out,
                              float activate, float deactivate, bool outgoingFirst)
{
    pushEntry(system, &m_stack, m_next != m_requested ? m_requested : m_next);
    return PathNode::changePath(node, in, out, activate, deactivate, outgoingFirst);
}
// BF2.exe 0x00837490. Signed count, upper clamp only; zero refuses the pop.
bool StackPathNode::popPath(float in, float out, float activate, float deactivate,
                             bool outgoingFirst, int count)
{
    int depth = 0;
    for (Entry* entry = m_stack; entry; entry = entry->next) ++depth;
    if (count > depth) count = depth;
    if (!count) return false;
    Node* node;
    do {
        Entry* entry = m_stack;
        if (entry) {
            node = entry->node;
            m_stack = entry->next;
            entry->next = nullptr;
            delete entry;
        } else node = nullptr;
        // Unsigned decrement retains x86 wrap for negative inputs.
        count = static_cast<int>(static_cast<unsigned int>(count) - 1u);
    } while (count);
    return PathNode::changePath(node, in, out, activate, deactivate, outgoingFirst);
}

bool changeNodePath(PathNode* path, Node* node, float in, float out,
                      float activate, float deactivate, bool outgoingFirst)
{
    if (auto* stack = dynamic_cast<StackPathNode*>(path))
        return stack->changePath(node, in, out, activate, deactivate, outgoingFirst);
    return path->changePath(node, in, out, activate, deactivate, outgoingFirst);
}

#if defined(_M_IX86)
static_assert(sizeof(PathNode) == 0x40, "client BFMeme PathNode");
static_assert(sizeof(StackPathNode) == 0x44, "client BFMeme StackPathNode");
#endif
} }
#endif
