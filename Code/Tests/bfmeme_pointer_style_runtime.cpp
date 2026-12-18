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
#include "../BF2/External/BFMeme/NativeSavedDispatch.h"
#include "../BF2/Menu/Bf2ButtonNode.h"
#include "../BF2/Menu/Bf2ObjectMarkerNode.h"
#include "../BF2/Menu/Bf2EditNode.h"
#include "../BF2/Core/Debug.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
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
    descriptor<LockPointerAction, Action>("LockPointerAction");
    descriptor<UnlockPointerAction, Action>("UnlockPointerAction");
    descriptor<PlayerInputIndexData, Data>("PlayerInputIndexData");
    descriptor<TextNode, Node>("TextNode");
    descriptor<SingleLineStyle, Style>("SingleLineStyle");
    LockPointerAction::getClassType()->addInstance();
    CHECK(UnlockPointerAction::getClassType()->getInstanceCount() == 0);
    LockPointerAction::getClassType()->removeInstance();
    pointers(); text(); singleLine();
    std::printf("BFMeme pointer and style: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
