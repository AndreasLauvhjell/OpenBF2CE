#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme EffectNode family.
#include "StateEffectNodes.h"
#if !DEDICATED
#include "Data.h"
#include "Stream.h"
#include "TypeDescriptor.h"
#include "../../Math/PortableX87.h"
#include <cstring>
namespace dice { namespace meme {
namespace {
std::uint32_t stateWord(const float& value)
{
    std::uint32_t word;
    std::memcpy(&word, &value, sizeof(word));
    return word;
}
// Each conditional painter builds this same seven-word context before Node::paint.
void paintWithEffect(Node* node, Effect* effect, float level, System* system,
                     const NodeState* state, const Rect* bounds, const Rect* clip, RenderContext* context)
{
    RenderContext nested{context, effect, context->field08, context->field0c,
                         context->field10, context->field14, level};
    node->Node::paint(system, state, bounds, clip, &nested);
}
}

// BF2.exe 0x0082D220: allocation/null branch is supplied by ClassTypeDescriptor.
VariableEffectNode::VariableEffectNode() : EffectNode(), m_level(nullptr) {}
unsigned int VariableEffectNode::getObjectSize() { return sizeof(VariableEffectNode); }
// BF2.exe 0x0082CFA0
TypeDescriptor* VariableEffectNode::getClassType()
{
    // Table 0x0094A2E8: BF2.exe 0x0082D220 create; BF2.exe 0x0082CB70 addInstance;
    // BF2.exe 0x0082CB80 removeInstance; BF2.exe 0x0082CB90 getInstanceCount.
    static ClassTypeDescriptor<VariableEffectNode, EffectNode> type("dice::meme::VariableEffectNode");
    return &type;
}
// BF2.exe 0x0082CFA0
TypeDescriptor* VariableEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x0086FF70
TypeDescriptor* const registeredVariableEffectNodeType = VariableEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(VariableEffectNode) == 16, "client VariableEffectNode storage");
#endif

// BF2.exe 0x0082CDD0: allocation/null branch is supplied by ClassTypeDescriptor.
TransitionalEffectNode::TransitionalEffectNode() : EffectNode() {}
// BF2.exe 0x0082D020
TypeDescriptor* TransitionalEffectNode::getClassType()
{
    // Table 0x0094A328: BF2.exe 0x0082CDD0 create; BF2.exe 0x0082CBD0 addInstance;
    // BF2.exe 0x0082CBE0 removeInstance; BF2.exe 0x0082CBF0 getInstanceCount.
    static ClassTypeDescriptor<TransitionalEffectNode, EffectNode> type("dice::meme::TransitionalEffectNode");
    return &type;
}
// BF2.exe 0x0082D020
TypeDescriptor* TransitionalEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870010
TypeDescriptor* const registeredTransitionalEffectNodeType = TransitionalEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(TransitionalEffectNode) == 12, "client TransitionalEffectNode storage");
#endif

// BF2.exe 0x0082CE00: allocation/null branch is supplied by ClassTypeDescriptor.
TransitionalShowEffectNode::TransitionalShowEffectNode() : EffectNode() {}
// BF2.exe 0x0082D060
TypeDescriptor* TransitionalShowEffectNode::getClassType()
{
    // Table 0x0094A348: BF2.exe 0x0082CE00 create; BF2.exe 0x0082CC00 addInstance;
    // BF2.exe 0x0082CC10 removeInstance; BF2.exe 0x0082CC20 getInstanceCount.
    static ClassTypeDescriptor<TransitionalShowEffectNode, EffectNode> type("dice::meme::TransitionalShowEffectNode");
    return &type;
}
// BF2.exe 0x0082D060
TypeDescriptor* TransitionalShowEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870060
TypeDescriptor* const registeredTransitionalShowEffectNodeType = TransitionalShowEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(TransitionalShowEffectNode) == 12, "client TransitionalShowEffectNode storage");
#endif

// BF2.exe 0x0082CE30: allocation/null branch is supplied by ClassTypeDescriptor.
TransitionalHideEffectNode::TransitionalHideEffectNode() : EffectNode() {}
// BF2.exe 0x0082D0A0
TypeDescriptor* TransitionalHideEffectNode::getClassType()
{
    // Table 0x0094A368: BF2.exe 0x0082CE30 create; BF2.exe 0x0082CC30 addInstance;
    // BF2.exe 0x0082CC40 removeInstance; BF2.exe 0x0082CC50 getInstanceCount.
    static ClassTypeDescriptor<TransitionalHideEffectNode, EffectNode> type("dice::meme::TransitionalHideEffectNode");
    return &type;
}
// BF2.exe 0x0082D0A0
TypeDescriptor* TransitionalHideEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008700B0
TypeDescriptor* const registeredTransitionalHideEffectNodeType = TransitionalHideEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(TransitionalHideEffectNode) == 12, "client TransitionalHideEffectNode storage");
#endif

// BF2.exe 0x0082CE60: allocation/null branch is supplied by ClassTypeDescriptor.
NormalToFocusEffectNode::NormalToFocusEffectNode() : EffectNode() {}
// BF2.exe 0x0082D0E0
TypeDescriptor* NormalToFocusEffectNode::getClassType()
{
    // Table 0x0094A388: BF2.exe 0x0082CE60 create; BF2.exe 0x0082CC60 addInstance;
    // BF2.exe 0x0082CC70 removeInstance; BF2.exe 0x0082CC80 getInstanceCount.
    static ClassTypeDescriptor<NormalToFocusEffectNode, EffectNode> type("dice::meme::NormalToFocusEffectNode");
    return &type;
}
// BF2.exe 0x0082D0E0
TypeDescriptor* NormalToFocusEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870100
TypeDescriptor* const registeredNormalToFocusEffectNodeType = NormalToFocusEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(NormalToFocusEffectNode) == 12, "client NormalToFocusEffectNode storage");
#endif

// BF2.exe 0x0082CE90: allocation/null branch is supplied by ClassTypeDescriptor.
FocusEffectNode::FocusEffectNode() : EffectNode() {}
// BF2.exe 0x0082D120
TypeDescriptor* FocusEffectNode::getClassType()
{
    // Table 0x0094A3A8: BF2.exe 0x0082CE90 create; BF2.exe 0x0082CC90 addInstance;
    // BF2.exe 0x0082CCA0 removeInstance; BF2.exe 0x0082CCB0 getInstanceCount.
    static ClassTypeDescriptor<FocusEffectNode, EffectNode> type("dice::meme::FocusEffectNode");
    return &type;
}
// BF2.exe 0x0082D120
TypeDescriptor* FocusEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870150
TypeDescriptor* const registeredFocusEffectNodeType = FocusEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(FocusEffectNode) == 12, "client FocusEffectNode storage");
#endif

// BF2.exe 0x0082CEC0: allocation/null branch is supplied by ClassTypeDescriptor.
NotFocusEffectNode::NotFocusEffectNode() : EffectNode() {}
// BF2.exe 0x0082D160
TypeDescriptor* NotFocusEffectNode::getClassType()
{
    // Table 0x0094A3C8: BF2.exe 0x0082CEC0 create; BF2.exe 0x0082CCC0 addInstance;
    // BF2.exe 0x0082CCD0 removeInstance; BF2.exe 0x0082CCE0 getInstanceCount.
    static ClassTypeDescriptor<NotFocusEffectNode, EffectNode> type("dice::meme::NotFocusEffectNode");
    return &type;
}
// BF2.exe 0x0082D160
TypeDescriptor* NotFocusEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008701A0
TypeDescriptor* const registeredNotFocusEffectNodeType = NotFocusEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(NotFocusEffectNode) == 12, "client NotFocusEffectNode storage");
#endif

// BF2.exe 0x0082CEF0: allocation/null branch is supplied by ClassTypeDescriptor.
ExtendedNormalToFocusEffectNode::ExtendedNormalToFocusEffectNode() : NormalToFocusEffectNode(), m_min(0.0f), m_max(1.0f) {}
unsigned int ExtendedNormalToFocusEffectNode::getObjectSize() { return sizeof(ExtendedNormalToFocusEffectNode); }
// BF2.exe 0x0082D1A0
TypeDescriptor* ExtendedNormalToFocusEffectNode::getClassType()
{
    // Table 0x0094A3E8: BF2.exe 0x0082CEF0 create; BF2.exe 0x0082CCF0 addInstance;
    // BF2.exe 0x0082CD00 removeInstance; BF2.exe 0x0082CD10 getInstanceCount.
    static ClassTypeDescriptor<ExtendedNormalToFocusEffectNode, NormalToFocusEffectNode> type("dice::meme::ExtendedNormalToFocusEffectNode");
    return &type;
}
// BF2.exe 0x0082D1A0
TypeDescriptor* ExtendedNormalToFocusEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008701F0
TypeDescriptor* const registeredExtendedNormalToFocusEffectNodeType = ExtendedNormalToFocusEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(ExtendedNormalToFocusEffectNode) == 20, "client ExtendedNormalToFocusEffectNode storage");
#endif

// BF2.exe 0x0082CF30: allocation/null branch is supplied by ClassTypeDescriptor.
FocusToPressedEffectNode::FocusToPressedEffectNode() : EffectNode() {}
// BF2.exe 0x0082D290
TypeDescriptor* FocusToPressedEffectNode::getClassType()
{
    // Table 0x0094A408: BF2.exe 0x0082CF30 create; BF2.exe 0x0082CD20 addInstance;
    // BF2.exe 0x0082CD30 removeInstance; BF2.exe 0x0082CD40 getInstanceCount.
    static ClassTypeDescriptor<FocusToPressedEffectNode, EffectNode> type("dice::meme::FocusToPressedEffectNode");
    return &type;
}
// BF2.exe 0x0082D290
TypeDescriptor* FocusToPressedEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870240
TypeDescriptor* const registeredFocusToPressedEffectNodeType = FocusToPressedEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(FocusToPressedEffectNode) == 12, "client FocusToPressedEffectNode storage");
#endif

// BF2.exe 0x0082CF60: allocation/null branch is supplied by ClassTypeDescriptor.
ExtendedFocusToPressedEffectNode::ExtendedFocusToPressedEffectNode() : FocusToPressedEffectNode(), m_min(0.0f), m_max(1.0f) {}
unsigned int ExtendedFocusToPressedEffectNode::getObjectSize() { return sizeof(ExtendedFocusToPressedEffectNode); }
// BF2.exe 0x0082D1E0
TypeDescriptor* ExtendedFocusToPressedEffectNode::getClassType()
{
    // Table 0x0094A428: BF2.exe 0x0082CF60 create; BF2.exe 0x0082CD50 addInstance;
    // BF2.exe 0x0082CD60 removeInstance; BF2.exe 0x0082CD70 getInstanceCount.
    static ClassTypeDescriptor<ExtendedFocusToPressedEffectNode, FocusToPressedEffectNode> type("dice::meme::ExtendedFocusToPressedEffectNode");
    return &type;
}
// BF2.exe 0x0082D1E0
TypeDescriptor* ExtendedFocusToPressedEffectNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870290
TypeDescriptor* const registeredExtendedFocusToPressedEffectNodeType = ExtendedFocusToPressedEffectNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(ExtendedFocusToPressedEffectNode) == 20, "client ExtendedFocusToPressedEffectNode storage");
#endif

// BF2.exe 0x0082C440
bool VariableEffectNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamEffect(system, m_effect, "Effect", nullptr)) return false;
    return stream->streamData(system, m_level, "Effect level", nullptr) != false;
}
// BF2.exe 0x0082C350
void VariableEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                const Rect* clip, RenderContext* context)
{
    Effect* const effect = m_effect;
    if (!effect) { Node::paint(system, state, bounds, clip, context); return; }
    if (context->effect)
    {
        RenderContext nested{context, effect, context->field08, context->field0c,
                             context->field10, context->field14, 1.0f};
        nested.field18 = m_level ? m_level->getFloat(system) : 1.0f;
        Node::paint(system, state, bounds, clip, &nested);
    }
    else
    {
        context->effect = effect;
        context->field18 = m_level ? m_level->getFloat(system) : 1.0f;
        Node::paint(system, state, bounds, clip, context);
        context->effect = nullptr;
    }
}
// BF2.exe 0x0082C4E0, shared with ShowEffectNode::paint.
void TransitionalEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                    const Rect* clip, RenderContext* context)
{
    if (m_effect && stateWord(context->field0c) != 0x3f800000u)
        paintWithEffect(this, m_effect, context->field0c, system, state, bounds, clip, context);
    else Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x0082C540
void TransitionalShowEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                        const Rect* clip, RenderContext* context)
{
    if (m_effect && stateWord(context->field0c) != 0x3f800000u && stateWord(context->field08) == 0x3f800000u)
        paintWithEffect(this, m_effect, context->field0c, system, state, bounds, clip, context);
    else Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x0082C5B0
void TransitionalHideEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                        const Rect* clip, RenderContext* context)
{
    if (m_effect && stateWord(context->field0c) != 0x3f800000u && stateWord(context->field08) == 0xbf800000u)
        paintWithEffect(this, m_effect, context->field0c, system, state, bounds, clip, context);
    else Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x0082C620
void NormalToFocusEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                     const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    // Both unordered comparisons admit the effect, as the x87 status tests do.
    if (m_effect && !(decoded(state->current) < wide(1.0f)) && !(decoded(state->current) >= wide(2.0f)))
        paintWithEffect(this, m_effect, store(sub(decoded(state->current), wide(1.0f))),
                        system, state, bounds, clip, context);
    else Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x0082C6F0
void FocusEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                             const Rect* clip, RenderContext* context)
{
    if (m_effect && state->current < 0.0f)
        paintWithEffect(this, m_effect, 1.0f, system, state, bounds, clip, context);
    else Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x0082C760
void NotFocusEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                const Rect* clip, RenderContext* context)
{
    if (m_effect && !(state->current < 0.0f))
        paintWithEffect(this, m_effect, 1.0f, system, state, bounds, clip, context);
    else Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x0082CAA0, shared by both extended classes.
bool ExtendedNormalToFocusEffectNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamEffect(system, m_effect, "Effect", nullptr)) return false;
    if (!stream->streamFloat(&m_min, "Min value")) return false;
    return stream->streamFloat(&m_max, "Max value") != false;
}
// BF2.exe 0x0082CAA0
bool ExtendedFocusToPressedEffectNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamEffect(system, m_effect, "Effect", nullptr)) return false;
    if (!stream->streamFloat(&m_min, "Min value")) return false;
    return stream->streamFloat(&m_max, "Max value") != false;
}
// BF2.exe 0x0082C7D0
void ExtendedNormalToFocusEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                             const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    if (m_effect && !(decoded(state->current) < wide(1.0f)) && !(decoded(state->current) >= wide(2.0f)))
    {
        const Real fraction = sub(decoded(state->current), wide(1.0f));
        const float level = store(m_min < m_max
            ? add(mul(sub(wide(m_max), wide(m_min)), fraction), wide(m_min))
            : sub(wide(m_min), mul(sub(wide(m_min), wide(m_max)), fraction)));
        paintWithEffect(this, m_effect, level, system, state, bounds, clip, context);
    }
    else Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x0082C8D0
void FocusToPressedEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                      const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    if (m_effect && !(decoded(state->current) < wide(2.0f)) && !(decoded(state->current) >= wide(3.0f)))
        paintWithEffect(this, m_effect, store(sub(decoded(state->current), wide(2.0f))),
                        system, state, bounds, clip, context);
    else Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x0082C9A0
void ExtendedFocusToPressedEffectNode::paint(System* system, const NodeState* state, const Rect* bounds,
                                              const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    if (m_effect && !(decoded(state->current) < wide(2.0f)) && !(decoded(state->current) >= wide(3.0f)))
    {
        const Real fraction = sub(decoded(state->current), wide(2.0f));
        const float level = store(m_min < m_max
            ? add(mul(sub(wide(m_max), wide(m_min)), fraction), wide(m_min))
            : sub(wide(m_min), mul(sub(wide(m_min), wide(m_max)), fraction)));
        paintWithEffect(this, m_effect, level, system, state, bounds, clip, context);
    }
    else Node::paint(system, state, bounds, clip, context);
}
} }
#endif
