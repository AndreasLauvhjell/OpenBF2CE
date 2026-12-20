// [TEMP] [CHOSEN, not recovered] Match the fixture's supported image and platform.
#if !DEDICATED && !defined(_WIN32)
// [TEMP] Content-free observers for BF2.exe pointer actions and text painters.
// Production System, DynamicIndexPointer, Style and TextNode bodies are linked.
#include "../BF2/External/BFMeme/PointerActions.h"
#include "../BF2/External/BFMeme/DynamicIndexPointer.h"
#include "../BF2/External/BFMeme/SingleLineStyle.h"
#include "../BF2/External/BFMeme/TextNode.h"
#include "../BF2/External/BFMeme/System.h"
#include "../BF2/External/BFMeme/EventQueue.h"
#include "../BF2/External/BFMeme/Effect.h"
#include "../BF2/External/BFMeme/Quad.h"
#include "../BF2/External/BFMeme/Stream.h"
#include "../BF2/External/BFMeme/Tree.h"
#include "../BF2/External/BFMeme/Function.h"
#include "../BF2/External/BFMeme/TypeDescriptor.h"
#include "../BF2/External/BFMeme/PathNode.h"
#include "../BF2/External/BFMeme/PathActions.h"
#include "../BF2/External/BFMeme/NativeSavedDispatch.h"
#include "../BF2/Menu/Bf2ButtonNode.h"
#include "../BF2/Menu/Bf2ObjectMarkerNode.h"
#include "../BF2/Menu/Bf2EditNode.h"
#include "../BF2/Core/Debug.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>
#include <cstring>
using namespace dice::meme;
namespace {
int checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
[[noreturn]] void unrelated()
{ std::fputs("unexpected unrelated BFMeme collaborator\n", stderr); std::abort(); }
}
// [TEMP] Unrelated HUD suffix descriptors and registry persistence abort if reached.
namespace dice { namespace meme {
TypeDescriptor* BfEditNode::getClassType() { unrelated(); }
TypeDescriptor* Bf2EditNode::getClassType() { unrelated(); }
TypeDescriptor* Bf2ButtonNode::getClassType() { unrelated(); }
TypeDescriptor* Bf2ObjectMarkerNode::getClassType() { unrelated(); }
bool Bf2ButtonNode::releasePointerForHud() { unrelated(); }
bool Bf2ObjectMarkerNode::clearShowFlagsForHud() { unrelated(); }
TypeDescriptor* Tree::getClassType() { unrelated(); }
TypeDescriptor* Function::getClassType() { unrelated(); }
bool saveNamedObject(System*, Object*&) { unrelated(); }
} }
namespace {
template<class T, class Base> void descriptor(const char* name)
{
    TypeDescriptor* type = T::getClassType();
    CHECK(TypeDescriptor::find(name) == type && type->getBaseType() == Base::getClassType());
    CHECK(type->getInstanceSize() == sizeof(T) && type->getInstanceCount() == 0);
    type->removeInstance(); CHECK(type->getInstanceCount() == -1); type->addInstance();
    RuntimeObject* object = nullptr;
    CHECK(createRuntimeObject(object, type));
    CHECK(object && object->getType() == type && object->getObjectSize() == sizeof(T));
    CHECK(type->getInstanceCount() == 1);
    CHECK(destroyRuntimeObject(object) && !object && type->getInstanceCount() == 0);
}
template<class Member> void slot(Member m, unsigned int pe)
{ CHECK(native_dispatch::VirtualMember::decode(m).slot() == pe / 4 + 1); }
struct Surface : System
{
    Surface() : System(100, 100) {}
    void queue(EventQueue* value) { m_eventQueue = value; }
    std::vector<int> metrics;
    float getFontHeight(FontHandle) override { return 10; }
    bool getGlyphMetrics(int character, FontHandle, GlyphMetrics* out) override
    { metrics.push_back(character); *out = GlyphMetrics{1, 2, 3, 4, 5}; return true; }
};
struct PointerProbe : DynamicIndexPointer
{
    bool locked() const { return m_locked; }
    int assigned() const { return m_assignedCount; }
    int order(int i) const { return m_indexOrder[i]; }
    void mapping(int i, int value) { m_indexOrder[i] = value; }
};
struct Properties : Stream
{
    std::vector<std::string> labels;
    int stop = -1;
    bool accept(const char* label) { labels.emplace_back(label); return int(labels.size()) != stop; }
    bool streamNode0x88(System*, Node*&, const char* label, TypeDescriptor*) override { return accept(label); }
    bool streamData(System*, Data*&, const char* label, TypeDescriptor*) override { return accept(label); }
    bool streamStyle(System*, Style*&, const char* label, TypeDescriptor*) override { return accept(label); }
};
struct TextProbe : TextNode
{ void bind(Style* style, Data* data) { m_style = style; m_string = data; } };
struct Text : Data
{
    std::string text;
    explicit Text(const char* value) : text(value) {}
    int getCharacterElement(System*, int, int i) override
    { return i < int(text.size()) ? static_cast<unsigned char>(text[i]) : 0; }
};
struct StyleObserver : Style
{
    int calls = 0, element = -1;
    const Rect* area = nullptr;
    Data* string = nullptr;
    void drawText(System*, Data* d, int i, const Rect* b, const Rect*, RenderContext*) override
    { ++calls; string = d; element = i; area = b; }
};
struct Draw : Effect
{
    std::vector<int> characters, indices;
    std::vector<float> xs, ys;
    int stop = -1;
    bool drawCharacter(System*, int c, FontHandle, int i, Quad* q, RenderContext*) override
    {
        characters.push_back(c); indices.push_back(i);
        xs.push_back(q->corners[0].x); ys.push_back(q->corners[0].y);
        return int(characters.size()) != stop;
    }
};
void paths()
{
#if (defined(__i386__) || defined(__x86_64__)) && !defined(_MSC_VER)
    struct Precision {
        unsigned short saved;
        Precision() {
            asm volatile("fnstcw %0" : "=m"(saved));
            const unsigned short control = static_cast<unsigned short>(saved & ~0x300);
            asm volatile("fldcw %0" : : "m"(control));
        }
        ~Precision() { asm volatile("fldcw %0" : : "m"(saved)); }
    } precision;
#endif
    // [TEMP] Observe transition ordering and callback mutations without a renderer.
    struct Leaf : Node {
        int id;
        std::vector<int>* trace;
        bool answer = true;
        std::function<void()> callback;
        RenderContext paintContext{};
        Leaf(int value, std::vector<int>& events) : id(value), trace(&events) {}
        bool dispatchEvent(System*, const Rect*, const NodeState*, const NodeInputEvent* input) override
        { trace->push_back(id * 100 + input->type); if (callback) callback(); return false; }
        bool update(System*, const NodeState*, const Rect*, float) override
        { trace->push_back(id * 100); return answer; }
        void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext* context) override
        { trace->push_back(id * 100 + 99); paintContext = *context; }
    };
    struct Path : PathNode {
        void progress(float in, float out) { m_inProgress = in; m_outProgress = out; }
        void outgoing(Node* node) { m_outgoing = node; }
        float inProgress() const { return m_inProgress; }
        float outProgress() const { return m_outProgress; }
        Node* old() const { return m_outgoing; }
        void inRate(float value) { m_inRate = value; }
    };
    descriptor<PathNode, NameNode>("PathNode");
    Surface system;
    Rect rect{};
    const NodeState enabled = {1.0f, 1.0f};
    std::vector<int> trace;
    Leaf first(1, trace), second(2, trace);
    Path path;
    path.setChild(0, &first);
    CHECK(path.changePath(&second, 0, 0, 0, 0, true));
    CHECK(path.update(&system, &enabled, &rect, 0.1f));
    CHECK(path.old() == nullptr && path.getChild(0) == &second);
    CHECK(path.inProgress() == 1.0f && path.outProgress() == 1.0f);
    // The initial active path begins at progress zero, so its cleanup is show+shown.
    CHECK(trace == std::vector<int>({114, 118, 115, 116, 217, 213, 214, 200}));
    trace.clear();
    path.outgoing(&first); path.progress(0.25f, 0.75f);
    RenderContext context = {nullptr, nullptr, -1, 0.8f, 3, 4, 5};
    path.paint(&system, &enabled, &rect, nullptr, &context);
    CHECK(trace == std::vector<int>({199, 299}));
    CHECK(std::fabs(first.paintContext.field0c - 0.4f) < 0.000001f);
    CHECK(std::fabs(second.paintContext.field0c - 0.2f) < 0.000001f);
    // 8367DA..83680F and 836899..8368E4 copy negative field08, otherwise use one.
    CHECK(second.paintContext.field08 == -1.0f && first.paintContext.field08 == -1.0f);
    CHECK(first.paintContext.parent == &context && second.paintContext.parent == &context);
    trace.clear();
    // A nonzero first-stage duration never enters the second stage on the same tick.
    path.setChild(0, &first); path.progress(1.0f, 1.0f); path.outgoing(nullptr);
    path.changePath(&second, 0.5f, 0.5f, 0.5f, 0.5f, false);
    CHECK(path.update(&system, &enabled, &rect, 0.5f));
    CHECK(path.inProgress() == 0.0f && path.outProgress() == 0.0f && path.old() == &first);
    CHECK(path.update(&system, &enabled, &rect, 0.5f));
    CHECK(path.inProgress() == 1.0f && path.outProgress() == 1.0f && !path.old());
    path.changePath(&second, 0, 0, 0, 0, true); // Same request retains order and rates.
    path.outgoing(&first); path.progress(0.3f, 0.7f); trace.clear();
    path.paint(&system, &enabled, &rect, nullptr, &context);
    CHECK(trace == std::vector<int>({299, 199}));
    first.answer = false;
    CHECK(!path.update(&system, &enabled, &rect, 0.0f));
    CHECK(trace.back() == 100); // The active child is skipped after outgoing refusal.
    // A callback can replace the next child during the pre-show event; later calls reload it.
    first.answer = true;
    path.setChild(0, nullptr); path.outgoing(nullptr);
    path.changePath(&second, 0, 0, 0, 0, true);
    second.callback = [&] { path.setChild(0, &first); };
    trace.clear();
    CHECK(path.update(&system, &enabled, &rect, 0.0f));
    CHECK(path.getChild(0) == &first && trace.back() == 100);

    // Both order branches share the field08 select. Values from 836805/8368C4:
    // negative -> original word; zero/positive/unordered -> 3F800000.
    for (bool order : {false, true}) {
        path.setChild(0, &first);
        path.changePath(&second, 0, 0, 0, 0, order);
        path.resetTransition();
        path.progress(0.5f, 0.5f);
        for (float parent : {-1.0f, 0.0f, 0.5f, 2.0f}) {
            context.field08 = parent;
            path.paint(&system, &enabled, &rect, nullptr, &context);
            CHECK(second.paintContext.field08 == (parent < 0 ? parent : 1.0f));
        }
    }
    // 836747 FMUL -> FSUBR at PC24, then FSTP float: 0.123f * 0.456f
    // rounds to 3D65BC88 before subtraction; the final word is 3F71A438.
    path.outgoing(&first); path.progress(1.0f, 0.456f);
    context.field0c = 0.123f;
    path.paint(&system, &enabled, &rect, nullptr, &context);
    std::uint32_t alphaBits;
    std::memcpy(&alphaBits, &first.paintContext.field0c, sizeof(alphaBits));
#if defined(_MSC_VER) && !defined(_M_IX86) && !defined(BF2_TEST_CLIENT_FLOAT)
    // Branch-policy fixture, not image-derived: current MSVC x64 binary64 differs
    // from retail PC24 at 836747. Remove this arm when the binary32 branch merges.
    CHECK(alphaBits == 0x3f71a437u);
#else
    CHECK(alphaBits == 0x3f71a438u);
#endif
    // The update's FMUL then FADD at PC24 rounds twice: 0.123f*0.456f
    // plus 0.123f stores 3E3762D8, rather than the double-only 3E3762D9.
    Path stepping;
    stepping.setChild(0, &first); stepping.progress(0.123f, 1.0f); stepping.inRate(0.456f);
    CHECK(stepping.update(&system, &enabled, &rect, 0.123f));
    const float progress = stepping.inProgress();
    std::uint32_t progressBits;
    std::memcpy(&progressBits, &progress, sizeof(progressBits));
#if defined(_MSC_VER) && !defined(_M_IX86) && !defined(BF2_TEST_CLIENT_FLOAT)
    // Branch-policy fixture, not image-derived: current MSVC x64 binary64 differs
    // from retail PC24 at 836D10. Remove this arm when the binary32 branch merges.
    CHECK(progressBits == 0x3e3762d9u);
#else
    CHECK(progressBits == 0x3e3762d8u);
#endif
}

void pathActions()
{
    descriptor<StackPathNode, PathNode>("StackPathNode");
    descriptor<SetPathAction, Action>("SetPathAction");
    descriptor<PushPathAction, SetPathAction>("PushPathAction");
    descriptor<PopPathAction, SetPathAction>("PopPathAction");
    struct Properties : Stream {
        std::vector<std::string> labels;
        std::vector<TypeDescriptor*> types;
        int stop = 0;
        bool accept(const char* label) { labels.emplace_back(label); return int(labels.size()) != stop; }
        bool streamNode(System*, Node*&, const char* label, TypeDescriptor* type) override
        { types.push_back(type); return accept(label); }
        bool streamFloat(float*, const char* label) override { return accept(label); }
        bool streamBool(bool*, const char* label) override { return accept(label); }
    };
    SetPathAction set; PushPathAction push; PopPathAction pop;
    // Literal order and early refusals: 831BCA..831C61, 831C9A..831D31,
    // 831D6C..831DDD. Pop omits Destination node but retains the +0C float.
    for (Action* action : {static_cast<Action*>(&set), static_cast<Action*>(&push), static_cast<Action*>(&pop)}) {
        Properties stream;
        CHECK(action->streamProperties(nullptr, &stream));
        std::vector<std::string> expected = {action == &set ? "Path node" : "Stack path node"};
        if (action != &pop) expected.push_back("Destination node");
        for (const char* label : {"In time", "Out time", "In wait time", "Out wait time", "Paint outnode over innode"})
            expected.push_back(label);
        CHECK(stream.labels == expected);
        CHECK(stream.types.front() == (action == &set ? PathNode::getClassType() : StackPathNode::getClassType()));
        if (action != &pop) CHECK(stream.types.back() == NameNode::getClassType());
        for (int stop = 1; stop <= int(expected.size()); ++stop) {
            Properties refusal; refusal.stop = stop;
            CHECK(!action->streamProperties(nullptr, &refusal) && int(refusal.labels.size()) == stop);
        }
        CHECK(!action->execute(nullptr, nullptr, nullptr, nullptr)); // 831F94/831FEB/832033
    }
    NameNode first, second, third;
    // 836AE7..836AEC rejects a null saved node: pushing from a null child
    // changes the requested path but leaves no entry to pop.
    StackPathNode empty;
    empty.setChild(0, nullptr);
    CHECK(empty.pushPath(nullptr, &first, 0, 0, 0, 0, true));
    CHECK(!empty.popPath(0, 0, 0, 0, true, 100));
    empty.resetTransition();
    CHECK(empty.getChild(0) == &first);
    // 836AF4..836AF6 suppresses a duplicate top. Repeating the same request
    // attempts to save first twice; pop(100) clamps to one, then empties.
    StackPathNode duplicate;
    duplicate.setChild(0, &first);
    CHECK(duplicate.pushPath(nullptr, &first, 0, 0, 0, 0, true));
    CHECK(duplicate.pushPath(nullptr, &first, 0, 0, 0, 0, true));
    CHECK(duplicate.popPath(0, 0, 0, 0, true, 1));
    CHECK(!duplicate.popPath(0, 0, 0, 0, true, 1));
    CHECK(duplicate.pushPath(nullptr, &first, 0, 0, 0, 0, true));
    CHECK(duplicate.pushPath(nullptr, &first, 0, 0, 0, 0, true));
    CHECK(duplicate.popPath(0, 0, 0, 0, true, 100));
    duplicate.resetTransition();
    CHECK(duplicate.getChild(0) == &first);
    CHECK(!duplicate.popPath(0, 0, 0, 0, true, 1));
    StackPathNode stack;
    stack.setChild(0, &first);
    // 836BE0 saves requested during a pending transition; 836AE0 suppresses
    // null/duplicate tops. 837490 clamps a positive count and zero refuses.
    CHECK(stack.pushPath(nullptr, &second, 0, 0, 0, 0, true));
    CHECK(stack.pushPath(nullptr, &third, 0, 0, 0, 0, true));
    CHECK(stack.popPath(0, 0, 0, 0, true, 1)); stack.resetTransition();
    CHECK(stack.getChild(0) == &second);
    CHECK(stack.popPath(0, 0, 0, 0, true, 100)); stack.resetTransition();
    CHECK(stack.getChild(0) == &first);
    CHECK(!stack.popPath(0, 0, 0, 0, true, 1));
    stack.pushPath(nullptr, &second, 0, 0, 0, 0, true);
    CHECK(changeNodePath(&stack, &third, 0, 0, 0, 0, true));
    CHECK(!stack.popPath(0, 0, 0, 0, true, 1)); // 836B80 deletes all stack links
    // Destructor with nonempty stack must leave the three borrowed nodes alive.
    stack.pushPath(nullptr, &first, 0, 0, 0, 0, true);
}

void pointers()
{
    Surface system;
    PointerProbe pointer;
    EventQueue queue(4); system.queue(&queue);
    LockPointerAction lock; UnlockPointerAction unlock; PlayerInputIndexData indices;
    CHECK(!castDynamicIndexPointer(nullptr));
    Object other; CHECK(!castDynamicIndexPointer(&other));
    CHECK(castDynamicIndexPointer(&pointer) == &pointer);
    CHECK(!lock.execute(&system, nullptr, nullptr, nullptr));
    system.getPointerObject() = &other;
    CHECK(!unlock.execute(&system, nullptr, nullptr, nullptr));
    CHECK(indices.getFloatElement(&system, 0) == 0);
    CHECK(indices.getFloatElement(nullptr, 4) == 0);
    CHECK(indices.getElementCount(nullptr) == 4);
    system.getPointerObject() = &pointer;
    CHECK(!lock.execute(&system, nullptr, nullptr, nullptr) && pointer.locked() && pointer.assigned() == 0);
    for (int i = 0; i != 4; ++i) CHECK(pointer.order(i) == 100);
    CHECK(pointer.event1(&system, 1, 3, 1));
    CHECK(pointer.event1(&system, 1, 1, 1));
    CHECK(pointer.order(2) == 1 && pointer.order(0) == 2 && pointer.assigned() == 2);
    CHECK(indices.getFloatElement(&system, 0) == 2 && indices.getFloatElement(&system, 1) == 0);
    CHECK(indices.getFloatElement(&system, 2) == 0);
    pointer.mapping(1, 0); CHECK(indices.getFloatElement(&system, -1) == 1);
    CHECK(!lock.execute(&system, nullptr, nullptr, nullptr) && pointer.assigned() == 0);
    for (int i = 0; i != 4; ++i) CHECK(pointer.order(i) == 100);
    CHECK(pointer.event1(&system, 1, 4, 1));
    CHECK(!unlock.execute(&system, nullptr, nullptr, nullptr) && !pointer.locked() && pointer.assigned() == 0);
    for (int i = 0; i != 4; ++i) CHECK(pointer.order(i) == 100);
    Properties stream; CHECK(lock.streamProperties(&system, &stream));
    CHECK(stream.labels == std::vector<std::string>({"Input index data"}));
    Properties refusal; refusal.stop = 1; CHECK(!lock.streamProperties(&system, &refusal));
    system.getPointerObject() = nullptr;
    slot(&LockPointerAction::execute, 0x40); slot(&UnlockPointerAction::execute, 0x40);
    slot(&PlayerInputIndexData::getFloatElement, 0x58); slot(&PlayerInputIndexData::getElementCount, 0x68);
}
void cornerInterpolation()
{
    // 800A2B..800A8F: seven (second-first)*weight+first expressions,
    // xyz then rgba; no access to +1C. Dyadic values keep these goldens exact.
    QuadCorner first{1, 2, 3, {0, 0.25f, 0.5f, 1}, 123};
    QuadCorner second{5, 6, 7, {1, 0.75f, 0, 0}, 456};
    QuadCorner result{}; result.unused = 789;
    result.interpolate(&first, &second, 0.5f);
    CHECK(result.x == 3 && result.y == 4 && result.z == 5);
    CHECK(result.color.r == 0.5f && result.color.g == 0.5f && result.color.b == 0.25f && result.color.a == 0.5f);
    CHECK(result.unused == 789);
    first.interpolate(&first, &second, 1.0f);
    CHECK(first.x == 5 && first.y == 6 && first.z == 7 && first.unused == 123);
    CHECK(first.color.r == 1 && first.color.g == 0.75f && first.color.b == 0 && first.color.a == 0);
}

void text()
{
    TextProbe node; StyleObserver style; Text data("A");
    Rect bounds{1, 2, 3, 4, 5}; NodeState state{1, 1}; RenderContext context{};
    node.paintSelf(nullptr, &state, &bounds, nullptr, &context); CHECK(style.calls == 0);
    node.bind(&style, nullptr); node.paintSelf(nullptr, &state, &bounds, nullptr, &context); CHECK(style.calls == 0);
    node.bind(nullptr, &data); node.paintSelf(nullptr, &state, &bounds, nullptr, &context); CHECK(style.calls == 0);
    node.bind(&style, &data); node.paintSelf(nullptr, &state, &bounds, nullptr, &context);
    CHECK(style.calls == 1 && style.string == &data && style.element == 0 && style.area == &bounds);
    CHECK(bounds.y == 2);
    Properties stream; CHECK(node.streamProperties(nullptr, &stream));
    CHECK(stream.labels == std::vector<std::string>({"Next node", "String", "Style"}));
    for (int stop = 1; stop != 4; ++stop)
    { Properties refusal; refusal.stop = stop; CHECK(!node.streamProperties(nullptr, &refusal) && int(refusal.labels.size()) == stop); }
    slot(&TextNode::paintSelf, 0x68); slot(&TextNode::streamProperties, 0x30);
}
void singleLine()
{
    // Filter the shipped Error diagnostic through the real Debug filter.
    dice::hfe::turnOffAllDebug(dice::hfe::DebugTypeError);
    Surface system; SingleLineStyle style; Text data("A\r\nB"); Draw draw;
    RenderContext parent{nullptr, &draw, 0, 0, 0, 0, 0};
    RenderContext context{&parent, nullptr, 0, 0, 0, 0, 0};
    Rect bounds{0, 0, 100, 100, 0};
    style.drawText(&system, &data, 0, &bounds, nullptr, &context);
    CHECK(draw.characters == std::vector<int>({65, 32, 66}));
    CHECK(draw.indices == std::vector<int>({0, 2, 3}));
    CHECK(draw.xs == std::vector<float>({1, 7, 13}) && draw.ys == std::vector<float>({5, 5, 5}));
    CHECK(system.metrics == draw.characters);
    Draw wrapped; RenderContext wrapParent{nullptr, &wrapped, 0, 0, 0, 0, 0}; context.parent = &wrapParent;
    bounds.width = 6; bounds.height = 20;
    style.drawText(&system, &data, 0, &bounds, nullptr, &context);
    CHECK(wrapped.characters == std::vector<int>({65}));
    Draw refused; refused.stop = 1; RenderContext refuseParent{nullptr, &refused, 0, 0, 0, 0, 0}; context.parent = &refuseParent;
    bounds.width = 100; bounds.height = 100;
    style.drawText(&system, &data, 0, &bounds, nullptr, &context);
    CHECK(refused.characters.size() == 1);
    dice::hfe::turnOnAllDebug(dice::hfe::DebugTypeError);
    slot(&SingleLineStyle::drawText, 0x4c);
}
}
int main()
{
    cornerInterpolation();
    descriptor<LockPointerAction, Action>("LockPointerAction");
    descriptor<UnlockPointerAction, Action>("UnlockPointerAction");
    descriptor<PlayerInputIndexData, Data>("PlayerInputIndexData");
    descriptor<TextNode, Node>("TextNode");
    descriptor<SingleLineStyle, Style>("SingleLineStyle");
    LockPointerAction::getClassType()->addInstance();
    CHECK(UnlockPointerAction::getClassType()->getInstanceCount() == 0);
    LockPointerAction::getClassType()->removeInstance();
    pointers(); text(); singleLine(); paths(); pathActions();
    std::printf("BFMeme pointer and style: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
#endif
