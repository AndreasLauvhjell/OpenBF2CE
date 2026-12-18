// [TEMP] Content-free fixtures for BF2.exe 0x00833250..0x00834EA0.
#include "../BF2/External/BFMeme/OperatorData.h"
#include "../BF2/External/BFMeme/TranslateNode.h"
#include "../BF2/External/BFMeme/ButtonEvents.h"
#include "../BF2/External/BFMeme/CallFunctionVariableAction.h"
#include "../BF2/External/BFMeme/MultiplyColorEffect.h"
#include "../BF2/External/BFMeme/VertexColorEffect.h"
#include "../BF2/External/BFMeme/Function.h"
#include "../BF2/External/BFMeme/Stream.h"
#include "../BF2/External/BFMeme/Tree.h"
#include "../BF2/External/BFMeme/TypeDescriptor.h"
#include "../BF2/External/BFMeme/NativeSavedDispatch.h"
#include "../BF2/Menu/Bf2ButtonNode.h"
#include "../BF2/Menu/Bf2ObjectMarkerNode.h"
#include "../BF2/Menu/Bf2EditNode.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <vector>
using namespace dice::meme;
namespace {
int checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
[[noreturn]] void unusedCollaborator()
{ std::fputs("unexpected unrelated BFMeme collaborator\n", stderr); std::abort(); }
}
// [TEMP] These unrelated descriptor and HUD suffix paths are never exercised.
namespace dice { namespace meme {
TypeDescriptor* BfEditNode::getClassType() { unusedCollaborator(); }
TypeDescriptor* Bf2EditNode::getClassType() { unusedCollaborator(); }
TypeDescriptor* Bf2ButtonNode::getClassType() { unusedCollaborator(); }
TypeDescriptor* Bf2ObjectMarkerNode::getClassType() { unusedCollaborator(); }
bool Bf2ButtonNode::releasePointerForHud() { unusedCollaborator(); }
bool Bf2ObjectMarkerNode::clearShowFlagsForHud() { unusedCollaborator(); }
TypeDescriptor* Tree::getClassType() { unusedCollaborator(); }
TypeDescriptor* Style::getClassType() { unusedCollaborator(); }
void systemPrintf(System*, const char*, ...) { unusedCollaborator(); }
} }
namespace {
struct Sample : Data
{
    float value = 0;
    int gets = 0, sets = 0;
    std::function<void()> callback;
    float getFloat(System*) override { ++gets; if (callback) callback(); return value; }
    bool setFloat(System*, float v) override { ++sets; value = v; return false; }
};
template<class T> struct Arithmetic : T
{ void bind(Data* a, Data* b) { this->m_first = a; this->m_second = b; } };
struct Extended : ExtendedButtonEvent
{
    void repeat(int v) { m_repeatCount = v; }
    const unsigned char* repeatBytes() const { return reinterpret_cast<const unsigned char*>(&m_repeatCount); }
};
struct Button : ButtonEvent { void button(int v) { m_buttonType = v; } };
struct Any : AnyKeyEvent { void kind(int v) { m_eventType = v; } };
struct Translation : TranslateNode
{ void bind(Data* x, Data* y) { m_x = x; m_y = y; } };
struct Calling : CallFunctionVariableAction
{ void bind(Function* f, Data* d) { m_function = f; m_result = d; } };
struct FunctionSample : Function
{
    bool answer = true;
    int calls = 0;
    std::function<void()> callback;
    bool call(System*) override { ++calls; if (callback) callback(); return answer; }
};
struct Properties : Stream
{
    std::vector<std::string> labels;
    std::vector<EnumNext> nexts;
    std::vector<EnumName> names;
    int stop = -1, index = 0, repeat = 0;
    bool accept(const char* label) { labels.emplace_back(label); return int(labels.size()) != stop; }
    bool streamUByte(unsigned char* v, const char* n) override { *v = static_cast<unsigned char>(index); return accept(n); }
    bool streamEnum(int*, EnumNext next, EnumName name, const char* label) override
    { nexts.push_back(next); names.push_back(name); return accept(label); }
    bool streamInt(int* v, const char* n) override { *v = repeat; return accept(n); }
    bool streamFloat(float* v, const char* n) override
    { *v = static_cast<float>(labels.size() + 1); return accept(n); }
    bool streamData(System*, Data*&, const char* n, TypeDescriptor*) override { return accept(n); }
    bool streamFunction(System*, Function*&, const char* n, TypeDescriptor*) override { return accept(n); }
    bool streamNode0x88(System*, Node*&, const char* n, TypeDescriptor*) override { return accept(n); }
    bool streamString(char**, const char* n) override { return accept(n); }
};
struct NodeSink : Node
{
    Rect bounds{};
    const Rect* clip = nullptr;
    const NodeState* state = nullptr;
    RenderContext context{};
    RenderContext* original = nullptr;
    int paints = 0, updates = 0;
    void paint(System*, const NodeState* s, const Rect* b, const Rect* c, RenderContext* r) override
    { ++paints; state = s; bounds = *b; clip = c; context = *r; original = r; }
    bool update(System*, const NodeState* s, const Rect* b, float) override
    { ++updates; state = s; bounds = *b; return false; }
};
struct Visitor : NodeVisitor
{
    Visitor() : NodeVisitor(0) {}
    Rect bounds{};
    Node* seen = nullptr;
    NodeState* state = nullptr;
    void visit(System*, Node*& n, const Rect* b, NodeState* s) override { seen = n; bounds = *b; state = s; }
};
struct DrawSink : Effect
{
    int character = 0, index = 0, calls = 0;
    FontHandle font = 0;
    TextureHandle texture = 0;
    RenderContext* context = nullptr;
    bool drawCharacter(System*, int c, FontHandle f, int i, Quad*, RenderContext* r) override
    { ++calls; character = c; font = f; index = i; context = r; return false; }
    bool drawTexture(System*, TextureHandle t, Quad*, RenderContext* r) override
    { ++calls; texture = t; context = r; return false; }
};
template<class Member> void slot(Member m, unsigned int pe)
{ CHECK(native_dispatch::VirtualMember::decode(m).slot() == pe / 4 + 1); }
template<class T, class Base> void descriptor(const char* name)
{
    TypeDescriptor* type = T::getClassType();
    CHECK(TypeDescriptor::find(name) == type);
    CHECK(type->getBaseType() == Base::getClassType());
    CHECK(type->getInstanceSize() == sizeof(T));
    CHECK(type->getInstanceCount() == 0);
    type->removeInstance(); CHECK(type->getInstanceCount() == -1); type->addInstance();
    RuntimeObject* object = nullptr;
    CHECK(createRuntimeObject(object, type));
    CHECK(object && object->getType() == type && object->getObjectSize() == sizeof(T));
    CHECK(type->getInstanceCount() == 1);
    CHECK(destroyRuntimeObject(object) && !object && type->getInstanceCount() == 0);
}
void arithmetic()
{
    Arithmetic<AddData> add; Arithmetic<SubData> sub; Arithmetic<MulData> mul; Arithmetic<DivData> div;
    Sample first, second, replacement;
    std::vector<int> order;
    first.value = 12; second.value = 3; replacement.value = 100;
    first.callback = [&] { order.push_back(1); };
    second.callback = [&] { order.push_back(2); };
    add.bind(&first, &second); sub.bind(&first, &second); mul.bind(&first, &second); div.bind(&first, &second);
    CHECK(add.getFloat(nullptr) == 15 && order == std::vector<int>({2, 1})); order.clear();
    CHECK(sub.getFloat(nullptr) == 9 && order == std::vector<int>({1, 2})); order.clear();
    CHECK(mul.getFloat(nullptr) == 36 && order == std::vector<int>({2, 1})); order.clear();
    CHECK(div.getFloat(nullptr) == 4 && order == std::vector<int>({1, 2}));
    second.callback = [&] { add.bind(&replacement, &second); mul.bind(&replacement, &second); };
    CHECK(add.getFloat(nullptr) == 15); mul.bind(&first, &second); CHECK(mul.getFloat(nullptr) == 36);
    first.callback = [&] { sub.bind(&first, &replacement); div.bind(&first, &replacement); };
    CHECK(sub.getFloat(nullptr) == 9); div.bind(&first, &second); CHECK(div.getFloat(nullptr) == 4);
    first.callback = nullptr; second.callback = nullptr;
    add.bind(&first, nullptr); CHECK(add.getFloat(nullptr) == 0);
    sub.bind(nullptr, &second); CHECK(sub.getFloat(nullptr) == 0);
    mul.bind(nullptr, nullptr); CHECK(mul.getFloat(nullptr) == 0);
    div.bind(&first, nullptr); CHECK(div.getFloat(nullptr) == 0);
    first.value = 0; second.value = 0; div.bind(&first, &second);
    CHECK(std::isnan(div.getFloat(nullptr)));
    first.value = 1; CHECK(std::isinf(div.getFloat(nullptr)));
    Arithmetic<OperatorData> text; text.bind(&first, &second);
    CHECK(text.getCharacter(nullptr, 0) == '0'); // inherited getFloat, not an operand sample
    add.bind(&first, &second); first.value = 2.5f;
    char output[32]; add.getString(nullptr, output, 32);
    CHECK(std::string(output) == "2.500000000");
    first.value = -3.25f; add.getString(nullptr, output, 32);
    CHECK(std::string(output) == "-3.250000000");
    slot(&OperatorData::getCharacter, 0x64); slot(&AddData::getFloat, 0x5c);
    slot(&SubData::getFloat, 0x5c); slot(&MulData::getFloat, 0x5c); slot(&DivData::getFloat, 0x5c);
}
void events()
{
    struct ObservedEvent : Event
    {
        System* system = nullptr;
        const NodeInputEvent* input = nullptr;
        int calls = 0;
        bool answer = false;
        bool matches(System* s, const NodeInputEvent* e) override
        { system = s; input = e; ++calls; return answer; }
    } observed;
    NodeInputEvent observedInput{};
    CHECK(!matchesEvent(nullptr, nullptr, nullptr));
    CHECK(!matchesEvent(nullptr, &observed, &observedInput));
    CHECK(observed.calls == 1 && observed.input == &observedInput && observed.system == nullptr);
    observed.answer = true;
    CHECK(matchesEvent(nullptr, &observed, nullptr) && observed.calls == 2 && !observed.input);
    Button button; Extended extended; Any any; TypeEvent type;
    alignas(Extended) unsigned char storage[sizeof(Extended)];
    std::memset(storage, 0xa5, sizeof(storage));
    Extended* unconfigured = new(storage) Extended;
    for (unsigned int i = 0; i != sizeof(int); ++i) CHECK(unconfigured->repeatBytes()[i] == 0xa5);
    unconfigured->~Extended();
    NodeInputEvent event{1, 0, 1, 0, 0}; extended.repeat(0);
    CHECK(button.matches(nullptr, &event)); CHECK(extended.matches(nullptr, &event));
    event.first = std::numeric_limits<float>::quiet_NaN(); CHECK(!button.matches(nullptr, &event));
    button.button(16777217); event.first = 16777216.0f; CHECK(!button.matches(nullptr, &event)); button.button(1);
    event.first = 1; event.second = 1; CHECK(!extended.matches(nullptr, &event));
    event.second = 0;
    for (int i = 0; i != 24; ++i) { event.type = i; CHECK(any.matches(nullptr, &event) == (i == 1 || i == 4)); }
    for (int kind = 0; kind != 5; ++kind)
    {
        any.kind(kind);
        for (int i = 0; i != 24; ++i)
        { event.type = i; CHECK(any.matches(nullptr, &event) == (kind >= 1 && kind <= 3 && (i == kind || i == kind + 3))); }
    }
    any.kind(1);
    Properties p; p.index = 7; CHECK(button.streamProperties(nullptr, &p));
    CHECK(p.labels == std::vector<std::string>({"Input index (0 == all indexes)", "Event type", "Button type"}));
    CHECK(p.nexts[0](0) == 1 && p.nexts[0](2) == 3 && p.nexts[0](3) == 0 && p.nexts[0](-1) == 0);
    CHECK(std::string(p.names[0](3)) == "ButtonReleaseOutside");
    CHECK(p.nexts[1](21) == 22 && p.nexts[1](22) == 0);
    CHECK(std::string(p.names[1](21)) == "Alt. select" && !p.names[1](22));
    event.type = 1; CHECK(!button.matches(nullptr, &event)); event.index = 7; CHECK(button.matches(nullptr, &event));
    Properties a; CHECK(any.streamProperties(nullptr, &a));
    CHECK(std::string(a.names[0](1)) == "pressed" && std::string(a.names[0](3)) == "released outside");
    CHECK(!a.names[0](0) && !a.names[0](4));
    Properties t; CHECK(type.streamProperties(nullptr, &t));
    CHECK(t.nexts[0](22) == 23 && t.nexts[0](23) == 0);
    CHECK(std::string(t.names[0](22)) == "Update");
    event.index = 0; CHECK(type.matches(nullptr, &event));
    Properties e; e.repeat = 4; CHECK(extended.streamProperties(nullptr, &e));
    event.second = 4; CHECK(extended.matches(nullptr, &event));
    Properties refusal; refusal.stop = 1;
    CHECK(!button.streamProperties(nullptr, &refusal) && refusal.labels.size() == 1);
    slot(&ButtonEvent::matches, 0x40); slot(&ExtendedButtonEvent::matches, 0x40);
    slot(&AnyKeyEvent::matches, 0x40); slot(&TypeEvent::matches, 0x40);
}
void calling()
{
    Calling action; FunctionSample function; Sample result, replacement;
    CHECK(!action.execute(nullptr, nullptr, nullptr, nullptr));
    action.bind(&function, &result);
    CHECK(!action.execute(nullptr, nullptr, nullptr, nullptr)); CHECK(result.value == 1 && result.sets == 1);
    function.answer = false;
    CHECK(!action.execute(nullptr, nullptr, nullptr, nullptr)); CHECK(result.value == 0 && result.sets == 2);
    function.callback = [&] { action.bind(nullptr, &replacement); };
    CHECK(!action.execute(nullptr, nullptr, nullptr, nullptr)); CHECK(replacement.sets == 1 && result.sets == 2);
    Properties p; CHECK(action.streamProperties(nullptr, &p));
    CHECK(p.labels == std::vector<std::string>({"Function", "Result data"}));
    slot(&Calling::execute, 0x40);
}
void nodesAndColor()
{
    Translation translation; ClipNode clip; NodeSink sink; Sample x, y;
    Rect bounds{1, 2, 3, 4, 5}, oldClip{0, 0, 100, 100, 0}; NodeState state{1, 1};
    RenderContext context{nullptr, nullptr, 2, 3, 4, 5, 6};
    clip.setChild(0, &sink); clip.paint(nullptr, &state, &bounds, &oldClip, &context);
    CHECK(sink.clip == &bounds && sink.state == &state && sink.original == &context);
    x.value = 10; y.value = -5; translation.bind(&x, &y); translation.setChild(0, &sink);
    translation.paint(nullptr, &state, &bounds, &oldClip, &context);
    CHECK(sink.bounds.x == 11 && sink.bounds.y == -3 && sink.bounds.z == 5);
    CHECK(sink.state == translation.getState() && sink.clip == &oldClip && sink.original == &context);
    Effect effect; context.effect = &effect;
    translation.getState()->target = 2; translation.getState()->current = -2;
    translation.paint(nullptr, &state, &bounds, &oldClip, &context);
    CHECK(sink.context.parent == &context && !sink.context.effect && sink.context.field10 == 3);
    CHECK(sink.context.field14 == 1 && sink.context.field18 == 1 && context.field18 == 6);
    Visitor visitor; translation.visitChildren(nullptr, &state, &bounds, &visitor);
    CHECK(visitor.seen == &sink && visitor.bounds.x == 11 && visitor.state == translation.getState());
    MultiplyColorEffect multiply; DrawSink draw;
    *multiply.getColor() = {2, 3, 4, 5};
    const Color color{0.5f, 0.25f, 0.125f, 0.1f};
    Quad quad(&bounds, nullptr, &color);
    RenderContext parent{nullptr, &draw, 0, 0, 0, 0, 0};
    RenderContext child{&parent, &multiply, 0, 0, 0, 0, 0};
    CHECK(!multiply.drawCharacter(nullptr, 65, 7, 9, &quad, &child));
    for (const auto& c : quad.corners) CHECK(c.color.r == 1 && c.color.g == 0.75f && c.color.b == 0.5f && c.color.a == 0.5f);
    CHECK(draw.character == 65 && draw.font == 7 && draw.index == 9 && draw.context == &parent);
    CHECK(!multiply.drawTexture(nullptr, 11, &quad, &child)); CHECK(draw.texture == 11 && draw.calls == 2);
    slot(&TranslateNode::paint, 0x54); slot(&TranslateNode::update, 0x58); slot(&TranslateNode::getState, 0x60);
    slot(&ClipNode::paint, 0x54); slot(&MultiplyColorEffect::drawCharacter, 0x4c); slot(&MultiplyColorEffect::drawTexture, 0x50);
}
void vertexColors()
{
    VertexColorEffect color;
    MultiplyVertexColorEffect multiply;
    DrawSink sink;
    RenderContext parent{nullptr, &sink, 0, 0, 0, 0, 0};
    RenderContext context{&parent, nullptr, 0, 0, 0, 0, 0};
    Rect bounds{0, 0, 1, 1, 0};
    Quad quad(&bounds, nullptr);
    CHECK(!color.drawTexture(nullptr, 13, &quad, &context));
    for (const auto& corner : quad.corners)
        CHECK(corner.color.r == 1 && corner.color.g == 1 && corner.color.b == 1 && corner.color.a == 1);
    Properties properties;
    CHECK(color.streamProperties(nullptr, &properties));
    CHECK(properties.labels == std::vector<std::string>({
        "Top left red", "Top left green", "Top left blue", "Top left alpha",
        "Top right red", "Top right green", "Top right blue", "Top right alpha",
        "Bottom right red", "Bottom right green", "Bottom right blue", "Bottom right alpha",
        "Bottom left red", "Bottom left green", "Bottom left blue", "Bottom left alpha"}));
    CHECK(!color.drawCharacter(nullptr, 67, 17, 19, &quad, &context));
    CHECK(sink.character == 67 && sink.font == 17 && sink.index == 19 && sink.context == &parent);
    Properties multipliers; CHECK(multiply.streamProperties(nullptr, &multipliers));
    CHECK(!multiply.drawTexture(nullptr, 23, &quad, &context));
    for (int i = 0; i != 4; ++i)
    {
        const Color& c = quad.corners[i].color;
        CHECK(c.r == (i * 4 + 1) * (i * 4 + 1));
        CHECK(c.g == (i * 4 + 2) * (i * 4 + 2));
        CHECK(c.b == (i * 4 + 3) * (i * 4 + 3));
        CHECK(c.a == (i * 4 + 4) * (i * 4 + 4));
    }
    CHECK(!multiply.drawCharacter(nullptr, 71, 29, 31, &quad, &context));
    CHECK(sink.character == 71 && sink.font == 29 && sink.index == 31);
    CHECK(sink.calls == 4 && sink.texture == 23);
    for (int stop = 1; stop != 17; ++stop)
    {
        Properties refusal; refusal.stop = stop;
        CHECK(!color.streamProperties(nullptr, &refusal) && int(refusal.labels.size()) == stop);
    }
    slot(&VertexColorEffect::streamProperties, 0x30);
    slot(&VertexColorEffect::drawCharacter, 0x4c); slot(&VertexColorEffect::drawTexture, 0x50);
    slot(&MultiplyVertexColorEffect::drawCharacter, 0x4c); slot(&MultiplyVertexColorEffect::drawTexture, 0x50);
}
}
int main()
{
    descriptor<OperatorData, Data>("OperatorData");
    descriptor<AddData, OperatorData>("AddData"); descriptor<SubData, OperatorData>("SubData");
    descriptor<MulData, OperatorData>("MulData"); descriptor<DivData, OperatorData>("DivData");
    descriptor<TranslateNode, Node>("TranslateNode"); descriptor<ClipNode, Node>("ClipNode");
    descriptor<ButtonEvent, TypeEvent>("ButtonEvent"); descriptor<ExtendedButtonEvent, TypeEvent>("ExtendedButtonEvent");
    descriptor<AnyKeyEvent, Event>("AnyKeyEvent"); descriptor<TypeEvent, Event>("TypeEvent");
    descriptor<CallFunctionVariableAction, CallFunctionAction>("CallFunctionVariableAction");
    descriptor<MultiplyColorEffect, ColorEffect>("MultiplyColorEffect");
    descriptor<VertexColorEffect, Effect>("VertexColorEffect");
    descriptor<MultiplyVertexColorEffect, Effect>("MultiplyVertexColorEffect");
    AddData::getClassType()->addInstance();
    CHECK(AddData::getClassType()->getInstanceCount() == 1 && SubData::getClassType()->getInstanceCount() == 0);
    AddData::getClassType()->removeInstance();
    slot(&TypeDescriptor::getBaseType, 0x04); slot(&TypeDescriptor::create, 0x08);
    slot(&TypeDescriptor::addInstance, 0x10); slot(&TypeDescriptor::removeInstance, 0x14);
    slot(&TypeDescriptor::getInstanceCount, 0x18); slot(&TypeDescriptor::getInstanceSize, 0x1c);
    arithmetic(); events(); calling(); nodesAndColor(); vertexColors();
    std::printf("BFMeme arithmetic and input: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
