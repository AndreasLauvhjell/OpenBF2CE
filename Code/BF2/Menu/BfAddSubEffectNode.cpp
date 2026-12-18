#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Individual source placement [INFERRED] beside the menu effect nodes.
#include "BfAddSubEffectNode.h"
#if !DEDICATED
#include "../External/BFMeme/Action.h"
#include "../External/BFMeme/Data.h"
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include "../External/BFMeme/NativeSavedDispatch.h"
#include "../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x007CA1A0
BfAddSubEffectNode::BfAddSubEffectNode()
    : EffectNode(nullptr), m_value(nullptr), m_endValue(nullptr),
      m_startTime(nullptr), m_startPercentage(nullptr), m_endTime(nullptr), m_delay(nullptr),
      m_delayLeft(0), m_up(nullptr), m_go(nullptr), m_elapsed(0), m_difference(0),
      m_startAmount(0), m_endAmount(0), m_startRate(0), m_endRate(0), m_initialize(true) {}
// BF2.exe 0x007CA290
TypeDescriptor* BfAddSubEffectNode::getClassType()
{
    // Descriptor 0x009370C8; BF2.exe 0x007CA250 create;
    // BF2.exe 0x007CA040 addInstance; BF2.exe 0x007CA050 removeInstance;
    // BF2.exe 0x007CA060 getInstanceCount; BF2.exe 0x007CA1F0 getInstanceSize.
    static ClassTypeDescriptor<BfAddSubEffectNode, EffectNode> type("dice::meme::BfAddSubEffectNode");
    return &type;
}
// BF2.exe 0x007CA290
TypeDescriptor* BfAddSubEffectNode::getType() { return getClassType(); }
// BF2.exe 0x007CA1F0
unsigned int BfAddSubEffectNode::getObjectSize() { return sizeof(BfAddSubEffectNode); }
namespace {
// BF2.exe 0x0086B610
TypeDescriptor* const registeredBfAddSubEffectNodeType = BfAddSubEffectNode::getClassType();
}
// BF2.exe 0x007C9740
bool BfAddSubEffectNode::streamProperties(System* system, Stream* stream)
{
    // The shipped visitor bypasses EffectNode's effect property.
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_value, "Value", nullptr)) return false;
    if (!stream->streamData(system, m_endValue, "End value", nullptr)) return false;
    if (!stream->streamData(system, m_startTime, "Start time", nullptr)) return false;
    if (!stream->streamData(system, m_startPercentage, "Start percentage", nullptr)) return false;
    if (!stream->streamData(system, m_endTime, "End time", nullptr)) return false;
    if (!stream->streamData(system, m_delay, "Delay", nullptr)) return false;
    if (!stream->streamData(system, m_up, "Up", nullptr)) return false;
    return stream->streamData(system, m_go, "Go", nullptr) != false;
}
// BF2.exe 0x007C9830
bool BfAddSubEffectNode::updateSelf(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    using namespace bf2x87;
    if (!m_value || !m_endValue || !m_startTime || !m_startPercentage ||
        !m_endTime || !m_delay || !m_up || !m_go) return false;
    const bool go = m_go->getFloat(system) != 0.0f;
    const bool up = m_up->getFloat(system) != 0.0f;
    if (!go) {
        m_go->setFloat(system, 0.0f);
        m_elapsed = m_difference = m_startAmount = m_endAmount = 0.0f;
        m_initialize = true;
        return true;
    }
    if (m_initialize) {
        Data* const value = m_value;
        const float endValue = m_endValue->getFloat(system);
        m_difference = store(sub(wide(endValue), wide(value->getFloat(system))));
        const Real startAmount = mul(wide(m_startPercentage->getFloat(system)), wide(m_difference));
        m_startAmount = store(startAmount);
        m_endAmount = store(sub(wide(m_difference), startAmount));
        const float startTime = m_startTime->getFloat(system);
        m_startRate = store(div(wide(m_startAmount), wide(startTime)));
        const float endTime = m_endTime->getFloat(system);
        m_endRate = store(div(wide(m_endAmount), wide(endTime)));
        m_delayLeft = m_delay->getFloat(system);
        m_initialize = false;
    }
    // FCOMP's unordered arm advances the interpolation as well.
    if (m_delayLeft > 0.01) {
        m_delayLeft = store(sub(wide(m_delayLeft), wide(delta)));
        return true;
    }
    m_elapsed = store(add(wide(delta), wide(m_elapsed)));
    float amount;
    if (m_startTime->getFloat(system) > m_elapsed) {
        amount = store(mul(wide(delta), wide(m_startRate)));
    } else {
        Data* const startTime = m_startTime;
        const float endTime = m_endTime->getFloat(system);
        const Real duration = add(wide(startTime->getFloat(system)), wide(endTime));
        if (!(duration > wide(m_elapsed))) {
            // The implementation is captured before sampling the end value, while
            // the receiver is reloaded afterward (PE +4C, intra-image Data call).
#if defined(_MSC_VER)
            using Setter = bool (__thiscall*)(Data*, System*, float);
            void* const* const methods = *reinterpret_cast<void* const* const*>(m_value);
            const Setter setter = reinterpret_cast<Setter>(methods[0x4C / 4]);
#else
            // [CHOSEN, not recovered] Native saved-table ABI under issue #36.
            native_dispatch::SavedVirtual<decltype(&Data::setFloat)> setter(m_value, &Data::setFloat);
#endif
            const float end = m_endValue->getFloat(system);
            setter(m_value, system, end);
            m_go->setFloat(system, 0.0f);
            return true;
        }
        amount = store(mul(wide(delta), wide(m_endRate)));
    }
    const Real value = add(wide(m_value->getFloat(system)), wide(amount));
    Data* const destination = m_value;
    const float result = store(value);
    // Both shipped branches add the amount, including the nominal down arm.
    if (up) destination->setFloat(system, result);
    else destination->setFloat(system, result);
    return true;
}
// BF2.exe 0x007CA200
BfAddSubNextEffectNode::BfAddSubNextEffectNode()
    : EffectNode(nullptr), m_value(nullptr), m_endValue(nullptr), m_nextAction(nullptr),
      m_startTime(nullptr), m_startPercentage(nullptr), m_endTime(nullptr), m_delay(nullptr),
      m_delayLeft(0), m_up(nullptr), m_go(nullptr), m_elapsed(0), m_difference(0),
      m_startAmount(0), m_endAmount(0), m_startRate(0), m_endRate(0), m_initialize(true) {}
// BF2.exe 0x007CA350
TypeDescriptor* BfAddSubNextEffectNode::getClassType()
{
    // Descriptor 0x00937128; BF2.exe 0x007CA270 create;
    // BF2.exe 0x007CA170 addInstance; BF2.exe 0x007CA180 removeInstance;
    // BF2.exe 0x007CA190 getInstanceCount; BF2.exe 0x007AAE00 getInstanceSize.
    static ClassTypeDescriptor<BfAddSubNextEffectNode, EffectNode> type("dice::meme::BfAddSubNextEffectNode");
    return &type;
}
// BF2.exe 0x007CA350
TypeDescriptor* BfAddSubNextEffectNode::getType() { return getClassType(); }
// BF2.exe 0x007AAE00
unsigned int BfAddSubNextEffectNode::getObjectSize() { return sizeof(BfAddSubNextEffectNode); }
namespace {
// BF2.exe 0x0086B6F0
TypeDescriptor* const registeredBfAddSubNextEffectNodeType = BfAddSubNextEffectNode::getClassType();
}
// BF2.exe 0x007C9CF0
bool BfAddSubNextEffectNode::streamProperties(System* system, Stream* stream)
{
    // The shipped visitor bypasses EffectNode's effect property.
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_value, "Value", nullptr)) return false;
    if (!stream->streamData(system, m_endValue, "End value", nullptr)) return false;
    if (!stream->streamData(system, m_startTime, "Start time", nullptr)) return false;
    if (!stream->streamData(system, m_startPercentage, "Start percentage", nullptr)) return false;
    if (!stream->streamData(system, m_endTime, "End time", nullptr)) return false;
    if (!stream->streamData(system, m_delay, "Delay", nullptr)) return false;
    if (!stream->streamData(system, m_up, "Up", nullptr)) return false;
    if (!stream->streamAction(system, m_nextAction, "Next action", nullptr)) return false;
    return stream->streamData(system, m_go, "Go", nullptr) != false;
}
// BF2.exe 0x007C9E00
bool BfAddSubNextEffectNode::updateSelf(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    using namespace bf2x87;
    if (!m_value || !m_endValue || !m_startTime || !m_startPercentage ||
        !m_endTime || !m_delay || !m_up || !m_go) return false;
    const bool go = m_go->getFloat(system) != 0.0f;
    const bool up = m_up->getFloat(system) != 0.0f;
    if (!go) {
        m_go->setFloat(system, 0.0f);
        m_elapsed = m_difference = m_startAmount = m_endAmount = 0.0f;
        m_initialize = true;
        return true;
    }
    if (m_initialize) {
        Data* const value = m_value;
        const float endValue = m_endValue->getFloat(system);
        m_difference = store(sub(wide(endValue), wide(value->getFloat(system))));
        const Real startAmount = mul(wide(m_startPercentage->getFloat(system)), wide(m_difference));
        m_startAmount = store(startAmount);
        m_endAmount = store(sub(wide(m_difference), startAmount));
        const float startTime = m_startTime->getFloat(system);
        m_startRate = store(div(wide(m_startAmount), wide(startTime)));
        const float endTime = m_endTime->getFloat(system);
        m_endRate = store(div(wide(m_endAmount), wide(endTime)));
        m_delayLeft = m_delay->getFloat(system);
        m_initialize = false;
    }
    // FCOMP's unordered arm advances the interpolation as well.
    if (m_delayLeft > 0.01) {
        m_delayLeft = store(sub(wide(m_delayLeft), wide(delta)));
        return true;
    }
    m_elapsed = store(add(wide(delta), wide(m_elapsed)));
    float amount;
    if (m_startTime->getFloat(system) > m_elapsed) {
        amount = store(mul(wide(delta), wide(m_startRate)));
    } else {
        Data* const startTime = m_startTime;
        const float endTime = m_endTime->getFloat(system);
        const Real duration = add(wide(startTime->getFloat(system)), wide(endTime));
        if (!(duration > wide(m_elapsed))) {
            // The implementation is captured before sampling the end value, while
            // the receiver is reloaded afterward (PE +4C, intra-image Data call).
#if defined(_MSC_VER)
            using Setter = bool (__thiscall*)(Data*, System*, float);
            void* const* const methods = *reinterpret_cast<void* const* const*>(m_value);
            const Setter setter = reinterpret_cast<Setter>(methods[0x4C / 4]);
#else
            // [CHOSEN, not recovered] Native saved-table ABI under issue #36.
            native_dispatch::SavedVirtual<decltype(&Data::setFloat)> setter(m_value, &Data::setFloat);
#endif
            const float end = m_endValue->getFloat(system);
            setter(m_value, system, end);
            m_go->setFloat(system, 0.0f);
            Action* const action = m_nextAction;
            if (action) {
                const NodeInputEvent event = {1, 0, 0.0f, 0.0f, 0};
                action->execute(system, bounds, state, &event);
            }
            return true;
        }
        amount = store(mul(wide(delta), wide(m_endRate)));
    }
    const Real value = add(wide(m_value->getFloat(system)), wide(amount));
    Data* const destination = m_value;
    const float result = store(value);
    // Both shipped branches add the amount, including the nominal down arm.
    if (up) destination->setFloat(system, result);
    else destination->setFloat(system, result);
    return true;
}
#if defined(_M_IX86)
static_assert(sizeof(BfAddSubEffectNode) == 76, "client BfAddSubEffectNode storage");
static_assert(sizeof(BfAddSubNextEffectNode) == 80, "client BfAddSubNextEffectNode storage");
#endif
} }
#endif

