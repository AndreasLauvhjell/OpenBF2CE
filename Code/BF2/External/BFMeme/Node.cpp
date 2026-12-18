// Path [INFERRED]. Full Node table94A0F0 and every target's instructions read;
// only the evidence-complete callable prefix is emitted. The complete eight-slot
// descriptor and factory are available; missing suffix calls stop at their known
// callers.
#include "Node.h"
#if !DEDICATED
#include "Stream.h"
#include "TypeDescriptor.h"
#include "System.h"
#include "PathNode.h"
// Concrete menu node types permit event-20 dispatch while the shared Node suffix remains untyped.
#include "../../Menu/Bf2ButtonNode.h"
#include "../../Menu/Bf2ObjectMarkerNode.h"
#include "../../Menu/Bf2EditNode.h"
#include "../../Menu/BfEditNodeInt.h"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <algorithm>                    // [TEMP] HUD cost probe
#include <map>                          // [TEMP] HUD cost probe
#include <vector>                       // [TEMP] HUD cost probe
#include <string>                       // [TEMP] HUD cost probe
#include <unordered_map>                // [TEMP] Q2 double-paint detector
#include <chrono>                       // [TEMP] Q2 double-paint detector
#include "../../Core/FrameTiming.h"     // [TEMP] HUD cost probe (last include: windows.h)
namespace dice { namespace meme {
// [TEMP] Q2: double-paint detector. System::paint calls hudPassBegin once per paint pass; Node::paint notes the pass of every node.
// A node painted twice in one pass, or two passes less than 3 ms apart, are written to stderr with the node's type and name.
// [CHOSEN, not recovered] Test tree only. [RETIRE-WHEN: hud-double-found]
namespace {
unsigned g_paintPass = 0;
unsigned g_paintClosePasses = 0;
unsigned g_paintTwice = 0;
long long g_paintLastNs = 0;
std::unordered_map<const void*, unsigned>& paintLastPass()
{
    static std::unordered_map<const void*, unsigned> m;
    return m;
}
}
void hudPassBegin()
{
    const long long now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    ++g_paintPass;
    if (g_paintLastNs && now - g_paintLastNs < 3000000LL)
    {
        ++g_paintClosePasses;
        if (g_paintClosePasses <= 40)
            std::fprintf(stderr, "[TEMP hudtwice] paint pass %u only %.2f ms after the previous pass\n", g_paintPass, (now - g_paintLastNs) * 1.0e-6);
    }
    g_paintLastNs = now;
    if (g_paintPass % 1200u == 0)
        std::fprintf(stderr, "[TEMP hudtwice] passes %u close passes %u nodes painted twice in a pass %u\n", g_paintPass, g_paintClosePasses, g_paintTwice);
}
#if BF2_FRAME_TIMING_ENABLED
namespace {
// [TEMP] [CHOSEN, not recovered] HUD cost probe per node: quads submitted and time spent in each
// node's own paintSelf (children excluded), summed per report interval and written to the frame
// timing log under openbf2.debug.log. [RETIRE-WHEN: hud-perf-measured] test tree only.
struct HudNodeProbe
{
    const char* type;
    std::string name;       // [TEMP] 004: the element name from the HUD scripts
    long long   quads;
    long long   ticks;
    long long   paints;
};
std::map<const void*, HudNodeProbe>& hudNodeProbes()
{
    static std::map<const void*, HudNodeProbe> probes;
    return probes;
}
unsigned g_hudProbeSeq = 0;
unsigned g_hudProbeFrames = 0;       // System::paint passes since the last dump

void hudProbeDump(::dice::hfe::frametiming::Table* t)
{
    std::map<const void*, HudNodeProbe>& probes = hudNodeProbes();
    if (t->log && g_hudProbeFrames && ::dice::hfe::templog::enabled())
    {
        const double perFrame = 1.0 / g_hudProbeFrames;
        const double toMs = 1000.0 / static_cast<double>(t->frequency) * perFrame;
        // Per type: instances painted, quads and ms per frame.
        std::map<std::string, HudNodeProbe> byType;
        std::vector<std::pair<long long, const void*> > byQuads;
        for (std::map<const void*, HudNodeProbe>::const_iterator it = probes.begin(); it != probes.end(); ++it)
        {
            HudNodeProbe& sum = byType[it->second.type ? it->second.type : "?"];
            sum.quads  += it->second.quads;
            sum.ticks  += it->second.ticks;
            sum.paints += 1;
            byQuads.push_back(std::make_pair(it->second.quads, it->first));
        }
        std::fprintf(t->log, "[TEMP hudnode] frames %u nodes %u\n", g_hudProbeFrames,
                     static_cast<unsigned>(probes.size()));
        for (std::map<std::string, HudNodeProbe>::const_iterator it = byType.begin(); it != byType.end(); ++it)
        {
            if (it->second.quads == 0 && it->second.ticks * toMs < 0.005)
                continue;
            std::fprintf(t->log, "[TEMP hudnode] type %-40s nodes %4lld quads %8.1f ms %.3f\n",
                         it->first.c_str(), it->second.paints, it->second.quads * perFrame,
                         it->second.ticks * toMs);
        }
        std::sort(byQuads.begin(), byQuads.end());
        int shown = 0;
        for (std::vector<std::pair<long long, const void*> >::reverse_iterator it = byQuads.rbegin();
             it != byQuads.rend() && shown < 40 && it->first > 0; ++it, ++shown)
        {
            const HudNodeProbe& p = probes[it->second];
            std::fprintf(t->log, "[TEMP hudnode] top %p %-40s quads %8.1f ms %.3f paints %.2f name %s\n",
                         it->second, p.type ? p.type : "?", p.quads * perFrame, p.ticks * toMs,
                         p.paints * perFrame, p.name.empty() ? "-" : p.name.c_str());
        }
        std::fflush(t->log);
    }
    probes.clear();
    g_hudProbeFrames = 0;
}
}
#endif
// [TEMP] HUD cost probe: called by System::paint once per paint pass; dumps the per-node table
// after each frame-timing report.
void hudProbeFrame()
{
#if BF2_FRAME_TIMING_ENABLED
    ::dice::hfe::frametiming::Table* const t = ::dice::hfe::frametiming::activeTable();
    if (!t || !::dice::hfe::templog::enabled())
        return;
    if (t->reportSeq != g_hudProbeSeq)
    {
        g_hudProbeSeq = t->reportSeq;
        hudProbeDump(t);
    }
    ++g_hudProbeFrames;
#endif
}
namespace {
// PE descriptor table94A0CC, static counterA39768, storageA3976C. Metadata
// publication does not add the unknown Node+84/+88 virtual declarations.
class NodeTypeDescriptor : public TypeDescriptor
{
public:
    NodeTypeDescriptor() : TypeDescriptor("dice::meme::Node") {}
    TypeDescriptor* getBaseType() override { return Object::getClassType(); }
    // BF2.exe 0x0082C170
    RuntimeObject* create() override
    {
        // [CHOSEN, not recovered] [RETIRE-WHEN: node-native-prefix-publication]
        // Publishes the known native prefix; unsupported suffix calls retain diagnostic stops.
        void* allocation = ::operator new(sizeof(Node));
        return allocation ? new(allocation) Node : nullptr;
    }
    const char* getDescription() override { return nullptr; }
    // BF2.exe 0x0082C130
    void addInstance() override { ++instanceCount; }
    // BF2.exe 0x0082C140
    void removeInstance() override { --instanceCount; }       // 82C140, no zero guard
    // BF2.exe 0x0082C150
    int getInstanceCount() override { return instanceCount; }
    unsigned int getInstanceSize() override { return sizeof(Node); }
private:
    static int instanceCount;
};
int NodeTypeDescriptor::instanceCount = 0;
#if defined(_M_IX86)
static_assert(sizeof(NodeTypeDescriptor) == 16, "Node metadata stores its counter separately");
#endif
}

// BF2.exe 0x0082C190
TypeDescriptor* Node::getClassType() // 82C190, shared by the virtual getter
{
    static NodeTypeDescriptor type;
    return &type;
}
TypeDescriptor* Node::getType() { return getClassType(); }
// BF2.exe 0x0082C1D0
TypeDescriptor* Node::getChildType(int) { return getClassType(); } // 82C1D0, index ignored
TypeDescriptor* getNodeClassType() { return Node::getClassType(); }
namespace {
// CRT96E098 ->86FEF0 constructs this same descriptor and stores its address at
// Keep eager discovery as well as the native function-local lifetime.
TypeDescriptor* const registeredNodeType = Node::getClassType();
}

// BF2.exe 0x0083AE10
NodeVisitor::NodeVisitor(int mode) : m_mode(mode) {}
// BF2.exe 0x0083AE30
void NodeVisitor::traverse(System* system, Node*& node, const Rect* rect, NodeState* state)
{
    visit(system, node, rect, state);
}
void NodeVisitor::visit(System*, Node*&, const Rect*, NodeState*) {}
// BF2.exe 0x0083AE40
void NodeVisitor::traverse0x08(System* system, Node*& node, const Rect* rect, NodeState* state)
{
    traverse(system, node, rect, state);
}

// BF2.exe 0x0082C160
Node::Node() : m_next(nullptr) {}
Node::~Node() {}                                           // 835660, Object destructor only
unsigned int Node::getObjectSize() { return sizeof(Node); }
// BF2.exe 0x0082BD90
bool Node::streamProperties(System* system, Stream* stream)
{
    if (!Object::streamProperties(system, stream)) return false;
    return stream->streamNode0x88(system, m_next, "Next node", nullptr);
}
int Node::getChildCount() { return 1; }
// BF2.exe 0x0082BD70
Node*& Node::getChild(int) { return m_next; }                // 82BD70, index deliberately ignored
// BF2.exe 0x0082BD80
void Node::setChild(int, Node* child) { m_next = child; }    // 82BD80, no old-child destruction
// BF2.exe 0x0082BC30
void Node::visitChildren(System* system, NodeState* state, const Rect* rect, NodeVisitor* visitor)
{
    visitor->visit(system, m_next, rect, state);             // 82BC30, does not guard null next
}
// BF2.exe 0x0082BC60
void Node::paint(System* system, const NodeState* state, const Rect* rect,
                 const Rect* clip, RenderContext* context)
{
    {   // [TEMP] Q2 double-paint detector
        unsigned& last = paintLastPass()[this];
        if (last == g_paintPass)
        {
            ++g_paintTwice;
            if (g_paintTwice <= 80)
            {
                TypeDescriptor* const type = getType();
                const char* const nm = getName();
                std::fprintf(stderr, "[TEMP hudtwice] node %p type %s name %s painted twice in pass %u\n", static_cast<const void*>(this),
                             type ? type->getShortName() : "?", (nm && *nm) ? nm : "-", g_paintPass);
            }
        }
        last = g_paintPass;
    }
#if BF2_FRAME_TIMING_ENABLED
    // [TEMP] HUD cost probe: charge this node's own paintSelf (quads and time) to it.
    ::dice::hfe::frametiming::Table* const t = ::dice::hfe::frametiming::activeTable();
    if (t && ::dice::hfe::templog::enabled())
    {
        const long long quads0 = t->probe[::dice::hfe::frametiming::PrQdSubmit];
        const long long start  = ::dice::hfe::frametiming::now();
        // [TEMP] 004: remember the named node we are inside and the last named one, for unnamed nodes.
        static const char* inside = 0;
        static const char* before = 0;
        const char* const ownName = getName();
        const char* const outer = inside;
        if (ownName && *ownName)
            inside = ownName;
        paintSelf(system, state, rect, clip, context);
        inside = outer;
        const char* const previous = before;
        if (ownName && *ownName)
            before = ownName;
        HudNodeProbe& p = hudNodeProbes()[this];
        if (!p.type)
        {
            TypeDescriptor* const type = getType();
            p.type = type ? type->getShortName() : "?";
            if (ownName && *ownName)                        // [TEMP] 004
                p.name = ownName;
            else
                p.name = std::string("unnamed in ") + (outer ? outer : "?") + " after " + (previous ? previous : "?");
        }
        p.ticks  += ::dice::hfe::frametiming::now() - start;
        p.quads  += t->probe[::dice::hfe::frametiming::PrQdSubmit] - quads0;
        p.paints += 1;
    }
    else
#endif
    paintSelf(system, state, rect, clip, context);
    if (m_next) m_next->paint(system, state, rect, clip, context);
}
// BF2.exe 0x0082BCB0
bool Node::update(System* system, const NodeState* state, const Rect* rect, float delta)
{
    if (!updateSelf(system, state, rect, delta)) return false;
    if (m_next) return m_next->update(system, state, rect, delta);
    return true;
}
// BF2.exe 0x0082BD10
void Node::reset()
{
    resetNodeSelf(this);                                   // virtual+C4, recovered empty 83D270
    if (m_next) m_next->reset();                           // reload after self callback
}
NodeState* Node::getState() { return nullptr; }              // 80D430; derived getter evidence
bool Node::updateSelf(System*, const NodeState*, const Rect*, float) { return true; }
void Node::paintSelf(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) {}
// BF2.exe 0x0082BDE0
bool Node::dispatchEvent(System* system, const Rect* rect, const NodeState* state,
                         const NodeInputEvent* event)
{
    // The original has no null-event guard and never traverses m_next here.
    switch (event->type)
    {
    case 1:
    {
        const float secondValue = event->second;
        const int index = event->index;
        const float firstValue = event->first;
        const int second = static_cast<int>(secondValue);
        const int first = static_cast<int>(firstValue);
        return onEvent1(system, rect, state, first, index, second);
    }
    case 2:
    {
        const float firstValue = event->first;
        const int index = event->index;
        return onEvent2(system, rect, state, static_cast<int>(firstValue), index);
    }
    case 3:
    {
        const float firstValue = event->first;
        const int index = event->index;
        return onEvent3(system, rect, state, static_cast<int>(firstValue), index);
    }
    case 4:
    {
        const float secondValue = event->second;
        const int index = event->index;
        const float firstValue = event->first;
        const int second = static_cast<int>(secondValue);
        const int first = static_cast<int>(firstValue);
        return onEvent4(system, rect, state, first, index, second);
    }
    // The mapping is deliberately not numeric slot order. These typed calls
    // stop until +84/+88 is recovered, except the authorized native defaults.
    case 9:  return dispatchNodeEvent9(this, system, rect, state);
    case 10: return dispatchNodeEvent10(this, system, rect, state);
    case 11: return dispatchNodeEvent11(this, system, rect, state);
    case 12: return dispatchNodeEvent12(this, system, rect, state);
    case 15: return dispatchNodeEvent15(this, system, rect, state);
    case 16: return dispatchNodeEvent16(this, system, rect, state);
    case 13: return dispatchNodeEvent13(this, system, rect, state);
    case 17: return dispatchNodeEvent17(this, system, rect, state);
    case 18: return dispatchNodeEvent18(this, system, rect, state);
    case 14: return dispatchNodeEvent14(this, system, rect, state);
    case 7:  return dispatchNodeEvent7(this, system, rect, state);
    case 8:  return dispatchNodeEvent8(this, system, rect, state);
    case 21: return dispatchNodeEvent21(this, system, rect, state);
    case 20: return dispatchNodeEvent20(this, system, rect, state);
    default: return onEvent(system, event);                // includes5,6,19
    }
}
bool Node::onEvent(System*, const NodeInputEvent*) { return false; }
// BF2.exe 0x0082C110
bool Node::onEvent1(System*, const Rect*, const NodeState*, int, int, int) { return false; }
// BF2.exe 0x0082C120
bool Node::onEvent2(System*, const Rect*, const NodeState*, int, int) { return false; }
bool Node::onEvent3(System*, const Rect*, const NodeState*, int, int) { return false; }
bool Node::onEvent4(System*, const Rect*, const NodeState*, int, int, int) { return false; }

// [TEMP] [CHOSEN, not recovered] [RETIRE-WHEN: node-suffix-call-frontiers]
// Known caller adapters stop before unknown virtual access, except explicitly tracked native defaults.
// Replace with virtual calls when the complete suffix, including slots 0x84 and 0x88, is typed.
bool dispatchNodeEvent9(Node*, System*, const Rect*, const NodeState*)
{
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-startup-event-native-defaults]
    // Current node classes return false for event 9; recheck before publishing a different handler.
    return false;
}

// Routes node events 10, 11, 12, 15 and 18 to their empty defaults. Event 16 remains a frontier.
// [CHOSEN, not recovered] Uses free functions while the virtual suffix is incomplete.
// [RETIRE-WHEN: node-suffix-call-frontiers] Replace routing after the full typed suffix, including slots 0x84 and 0x88, is known.

bool dispatchNodeEvent10(Node*, System*, const Rect*, const NodeState*)
{
    // +90: the fully read PE455410 false default in 74/74 tables. See the banner above.
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-suffix-call-frontiers]
    return false;
}
bool dispatchNodeEvent11(Node*, System*, const Rect*, const NodeState*)
{
    // +94: the fully read PE455410 false default in 74/74 tables. See the banner above.
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-suffix-call-frontiers]
    return false;
}
bool dispatchNodeEvent12(Node*, System*, const Rect*, const NodeState*)
{
    // +98: the fully read PE455410 false default in 74/74 tables. See the banner above.
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-suffix-call-frontiers]
    return false;
}
bool dispatchNodeEvent15(Node*, System*, const Rect*, const NodeState*)
{
    // +9C: the fully read PE455410 false default in 74/74 tables. See the banner above.
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-suffix-call-frontiers]
    return false;
}
// BF2.exe 0x007AA9B0
bool dispatchNodeEvent16(Node* node, System* system, const Rect* rect, const NodeState* state)
{
    // [CHOSEN, not recovered] Native suffix routing, as for the edit nodes below.
    // [RETIRE-WHEN: node-suffix-call-frontiers] Use typed +A0 dispatch after +84/+88 are known.
    if (PathNode* path = dynamic_cast<PathNode*>(node)) return path->resetTransition();
    // Match exact descriptors while the remaining Node suffix is untyped. BfEditNode/Bf2EditNode
    // +A0 (7AA9B0): drop focus and unlock the pointer, then the 455410 false default.
    TypeDescriptor* const type = node->getType();
    // [CHOSEN, not recovered] Extend the existing prefix-only +A0 routing by
    // exact registered descriptor identity; no unknown Node slots are emitted.
    // [RETIRE-WHEN: node-suffix-call-frontiers] Replace with typed Node +A0 dispatch
    // after the complete suffix and integer-focus event path are validated.
    // BF2.exe 0x007AACF0 is the BfEditNodeInt override reached by 0x0082BDE0.
    TypeDescriptor* const integerType = TypeDescriptor::find("dice::meme::BfEditNodeInt");
    if (integerType && type == integerType)
        return static_cast<BfEditNodeInt*>(node)->releaseIntegerFocus(system, rect, state);
    if (type == BfEditNode::getClassType() || type == Bf2EditNode::getClassType()) {
        BfEditNode* const edit = static_cast<BfEditNode*>(node);
        if (edit->m_focused) {
            edit->m_focused = false;
            system->unlockPointer();
        }
        return false;
    }
    // Every other class in this tree keeps Node's own +A0, the shared `return false` at 455410.
    return false;
}
bool dispatchNodeEvent13(Node*, System*, const Rect*, const NodeState*)
{
    // Published nodes return false for event 13; list-box factories with nonempty handlers remain withheld.
    // [CHOSEN, not recovered] Uses native default routing.
    // [RETIRE-WHEN: node-startup-event-native-defaults] Complete typed dispatch and slots 0x84 and 0x88 before publishing those factories.
    return false;
}
bool dispatchNodeEvent17(Node*, System*, const Rect*, const NodeState*)
{
    // Event 17 returns false for all currently supported node classes; recheck this when adding subclasses.
    // [CHOSEN, not recovered] Uses native default routing.
    // [RETIRE-WHEN: node-event17-native-default] Replace with typed virtual dispatch when its interface is known.
    return false;
}
bool dispatchNodeEvent18(Node*, System*, const Rect*, const NodeState*)
{
    // +AC: the fully read PE455410 false default in 74/74 tables. See the banner above.
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-suffix-call-frontiers]
    return false;
}
bool dispatchNodeEvent14(Node*, System*, const Rect*, const NodeState*)
{
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-startup-event-native-defaults]
    // Current node classes return false for this event; recheck before publishing a different handler.
    return false;
}
bool dispatchNodeEvent7(Node*, System*, const Rect*, const NodeState*)
{
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-startup-event-native-defaults]
    // Event 7 returns false for current node classes; recheck before publishing a different handler.
    return false;
}
bool dispatchNodeEvent8(Node*, System*, const Rect*, const NodeState*)
{
    // [CHOSEN, not recovered] [RETIRE-WHEN: node-startup-event-native-defaults]
    // Event 8 returns false for current node classes; recheck before publishing a different handler.
    return false;
}
bool dispatchNodeEvent21(Node*, System*, const Rect*, const NodeState*)
{
    // Event 21 returns false for all currently supported node classes; recheck this when adding subclasses.
    // [CHOSEN, not recovered] Uses native default routing.
    // [RETIRE-WHEN: node-startup-event-native-defaults] Replace with the complete typed virtual interface.
    return false;
}

// Dispatches the hide event using exact type identity until the suffix is typed.
// Marker and button nodes handle it and stop child traversal; other types return false.
// Requires a live node. Revisit dispatch before subclassing either handled type.
// [RETIRE-WHEN: node-suffix-call-frontiers] Replace with virtual dispatch once +84/+88
// are typed and the Node suffix can be declared contiguously.

bool dispatchNodeEvent20(Node* node, System*, const Rect*, const NodeState*)
{
    TypeDescriptor* const type = node->getType();
    if (type == Bf2ObjectMarkerNode::getClassType())
        return static_cast<Bf2ObjectMarkerNode*>(node)->clearShowFlagsForHud();
    if (type == Bf2ButtonNode::getClassType())
        return static_cast<Bf2ButtonNode*>(node)->releasePointerForHud();
    return false;                       // the 455410 default the other 72 tables carry
}
// Resets this node using the empty default shared by all currently supported node classes.
// Add typed virtual dispatch before publishing a subclass that overrides reset behavior.
void resetNodeSelf(Node*)
{
}

#if defined(_M_IX86)
static_assert(sizeof(Node) == 8, "client BFMeme Node");
#endif
static_assert(sizeof(NodeState) == 8, "client BFMeme interaction state");
static_assert(sizeof(NodeInputEvent) == 20, "client BFMeme input payload");
#if defined(_M_IX86)
static_assert(sizeof(RenderContext) == 28, "client BFMeme effect chain context");
static_assert(sizeof(NodeVisitor) == 8, "client BFMeme three-slot visitor");
#endif
} }
#endif
