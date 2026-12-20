// Node-state decoding and input traversal. Negative values encode -(value+1); names are [INFERRED].
#include "NodeState.h"
#if !DEDICATED
#include "System.h"
#include "InputNodeVisitors.h"
#include "../../Platform/X87Compat.h"
#include "../../Math/Vec3.h"
#include <cstring>
namespace dice { namespace meme {
// BF2.exe 0x00838E70; the current word is copied before encoding the target.
NodeState::NodeState(float targetValue, float currentValue, bool inside)
{
    std::memcpy(&current, &currentValue, sizeof(currentValue));
    if (inside)
        target = bf2x87::store(-bf2x87::add(bf2x87::wideQuiet(targetValue), bf2x87::wide(1.0f)));
    else
        std::memcpy(&target, &targetValue, sizeof(targetValue));
}

// BF2.exe 0x00836360; name [INFERRED]. FCOM of the old current precedes the store.
void NodeState::setCurrent(float value)
{
    if (bf2x87::less(bf2x87::wideQuiet(current), bf2x87::wide(0.0f)))
        current = bf2x87::store(-bf2x87::add(bf2x87::wideQuiet(value), bf2x87::wide(1.0f)));
    else
        std::memcpy(&current, &value, sizeof(value));
}
namespace {
// BF2.exe 0x007C1BB0; reference in ECX, extended ST0 result. Name [INFERRED].
// Real retains that result through the existing native x87 numeric policy.
bf2x87::Real __fastcall decoded(const float& value)
{
    const bf2x87::Operand loaded = bf2x87::wideQuiet(value);
    return bf2x87::less(loaded, bf2x87::wide(0.0f))
        ? -bf2x87::add(loaded, bf2x87::wide(1.0f)) : loaded;
}
// BF2.exe 0x0082BD30
float transitionRate(Node*, float target, float current) // 82BD30, receiver unused
{
    if (target < current) return -3.0f;
    if (target > current) return 3.0f;
    return 0.0f;
}
// BF2.exe 0x00836390
void setTarget(NodeState* state, float value, bool inside)
{ state->target = inside ? static_cast<float>(-(static_cast<double>(value) + 1.0)) : value; }
// BF2.exe 0x00838DA0
void setTargetValue(NodeState* state, float value) // 838DA0, retain encoded flag
{ setTarget(state, value, state->target < 0.0f); }
// BF2.exe 0x00838EA0
bool setCurrentInside(NodeState* state, System* system, bool inside)
{
    if (!system->getLockCount()) {
        if (inside) {
            if (state->current >= 0.0f) {
                state->current = static_cast<float>(-(static_cast<double>(state->current) + 1.0));
                return true;
            }
        } else if (state->current < 0.0f) {
            state->current = static_cast<float>(-(static_cast<double>(state->current) + 1.0));
            return true;
        }
    }
    return false;
}
bool pointerUnchanged(System* system)
{
    const float* previous = system->getPreviousPointerPosition();
    const float* current = system->getPointerPosition();
    hfe::Vec2 previousValue, currentValue;
    std::memcpy(&previousValue, previous, sizeof(previousValue));
    std::memcpy(&currentValue, current, sizeof(currentValue));
    return previousValue == currentValue;
}

// Complete three-slot table94EB2C. Source class spelling is [INFERRED].
// Event traversal crosses the first node even when it owns a state, but stops
// descending at subsequent state-owning nodes. Each emitted event gets a new visitor.
class StateEventVisitor : public NodeVisitor
{
public:
    // BF2.exe 0x00838DD0
    explicit StateEventVisitor(const NodeInputEvent& event)
        : NodeVisitor(0), m_event(event), m_first(true) {}
    // BF2.exe 0x00838E10
    void visit(System* system, Node*& node, const Rect* rect, NodeState* state) override
    {
        if (node) {
            dispatchNodeEvent(system, node, rect, state, &m_event);
            if (m_first) m_first = false;
            else if (node->getState()) return;
            node->visitChildren(system, state, rect, this);
        }
    }
private:
    NodeInputEvent m_event;
    bool m_first;
};
void emitStateEvent(int type, System* system, Node*& eventRoot, const Rect* rect, NodeState* state)
{
    const NodeInputEvent event = {type, 0, 0.0f, 0.0f, 0};
    StateEventVisitor visitor(event);
    visitor.traverse(system, eventRoot, rect, state);
}
#if defined(_M_IX86)
static_assert(sizeof(StateEventVisitor) == 32, "client state event visitor");
#endif
}
// BF2.exe 0x00838FB0
void updateNodeState(NodeState* state, System* system, Node* transitionSource,
                     Node* eventRoot, const Rect* rect, float delta, bool pointerInside, bool enabled)
{
    const float oldValue = static_cast<float>(decoded(state->current));
    const float targetValue = static_cast<float>(decoded(state->target));
    const float rate = transitionRate(transitionSource, targetValue, oldValue);
    const float nextValue = static_cast<float>(static_cast<double>(rate) * delta + decoded(state->current));
    if ((rate < 0.0f && nextValue <= decoded(state->target))
        || (rate > 0.0f && nextValue >= decoded(state->target))) {
        double value = decoded(state->target);
        if (state->current < 0.0f) value = -(value + 1.0);
        state->current = static_cast<float>(value);
    } else {
        state->current = state->current < 0.0f
            ? static_cast<float>(-(static_cast<double>(nextValue) + 1.0)) : nextValue;
    }

    if (!enabled) {
        if (state->current < 0.0f) {
            if (!system->getLockCount() && state->current < 0.0f)
                state->current = static_cast<float>(-(static_cast<double>(state->current) + 1.0));
            emitStateEvent(8, system, eventRoot, rect, state);
        }
        if (decoded(state->target) != 0.0)
            emitStateEvent(20, system, eventRoot, rect, state);
        state->target = pointerInside ? -1.0f : 0.0f;
        return;
    }

    if (decoded(state->target) == 0.0) {
        emitStateEvent(21, system, eventRoot, rect, state);
        state->target = state->target < 0.0f ? -2.0f : 1.0f;
    }
    if (setCurrentInside(state, system, pointerInside)) {
        if (pointerInside) emitStateEvent(7, system, eventRoot, rect, state);
        else {
            emitStateEvent(8, system, eventRoot, rect, state);
            if (decoded(state->target) == 2.0) setTargetValue(state, 1.0f);
        }
    }

    if (pointerInside) {
        if (state->target < 0.0f) {
            const double value = -(static_cast<double>(state->target) + 1.0);
            if (value == 3.0) {
                // Retail repeats the flag test even though the outer branch
                // already established the opposite. Preserve that quirk.
                if (state->target >= 0.0f) state->target = static_cast<float>(value);
            } else setTarget(state, 2.0f, pointerInside);
            if (!pointerUnchanged(system)) emitStateEvent(11, system, eventRoot, rect, state);
        } else {
            if (state->target == 3.0f) {
                if (state->target >= 0.0f)
                    state->target = static_cast<float>(-(static_cast<double>(state->target) + 1.0));
            } else setTarget(state, 2.0f, pointerInside);
            emitStateEvent(9, system, eventRoot, rect, state);
        }
        return;
    }

    if (state->target < 0.0f) {
        const double value = -(static_cast<double>(state->target) + 1.0);
        if (value == 3.0) {
            if (state->target < 0.0f) state->target = static_cast<float>(value);
        } else state->target = 1.0f;
        emitStateEvent(10, system, eventRoot, rect, state);
    } else if (state->current < 0.0f) {
        if (decoded(state->target) == 3.0) {
            if (state->target < 0.0f)
                state->target = static_cast<float>(-(static_cast<double>(state->target) + 1.0));
        } else state->target = 1.0f;
        if (!pointerUnchanged(system)) emitStateEvent(12, system, eventRoot, rect, state);
    }
}
} }
#endif
