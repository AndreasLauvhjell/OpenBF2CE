// [TEMP] Content-free fixtures for BF2.exe 0x00830990..0x00832CF0.
#include "../BF2/Platform/X87Compat.h"
#include "../BF2/External/BFMeme/TimedActionNodes.h"
#include "../BF2/External/BFMeme/VariableActions.h"
#include "../BF2/External/BFMeme/SinMoveEffect.h"
#include "../BF2/External/BFMeme/SizedStyles.h"
#include "../BF2/External/BFMeme/NativeSavedDispatch.h"
#include "../BF2/External/BFMeme/TypeDescriptor.h"
#include "../BF2/External/BFMeme/Event.h"
#include "../BF2/External/BFMeme/Data.h"
#include "../BF2/External/BFMeme/Quad.h"
#include "../BF2/Menu/Bf2ButtonNode.h"
#include "../BF2/Menu/Bf2ObjectMarkerNode.h"
#include "../BF2/Menu/Bf2EditNode.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <string>
#include <vector>
using namespace dice::meme;
namespace {
int checks, failures, warnings;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
[[noreturn]] void unexpectedHud()
{ std::fputs("unexpected HUD suffix in BFMeme action fixture\n", stderr); std::abort(); }
}
// [TEMP] HUD suffix collaborators are never reached by these timer/action paths.
namespace dice { namespace meme {
TypeDescriptor* BfEditNode::getClassType() { unexpectedHud(); }
TypeDescriptor* Bf2EditNode::getClassType() { unexpectedHud(); }
TypeDescriptor* Bf2ButtonNode::getClassType() { unexpectedHud(); }
TypeDescriptor* Bf2ObjectMarkerNode::getClassType() { unexpectedHud(); }
bool Bf2ButtonNode::releasePointerForHud() { unexpectedHud(); }
bool Bf2ObjectMarkerNode::clearShowFlagsForHud() { unexpectedHud(); }
void systemPrintf(System*, const char*, ...) { ++warnings; }
} }
namespace {
struct Sample : Data
{
    float value = 0.0f;
    int gets = 0, sets = 0, element = 0;
    std::function<void()> sample;
    std::string text, assigned;
    float getFloat(System*) override { ++gets; if (sample) sample(); return value; }
    bool setFloat(System*, float v) override { value = v; ++sets; return false; }
    bool setFloatElement(System*, int i, float v) override { element = i; value = v; ++sets; return false; }
    int getCharacter(System*, int i) override { return i < int(text.size()) ? text[i] : 0; }
    bool setString(System*, const char* s) override { assigned = s; ++sets; return false; }
};
struct OtherSample : Sample
{
    bool called = false;
    bool setFloatElement(System*, int, float) override { called = true; return true; }
};
struct Recorder : Action
{
    int calls = 0;
    NodeInputEvent event{};
    const Rect* bounds = nullptr;
    const NodeState* state = nullptr;
    bool execute(System*, const Rect* b, const NodeState* s, const NodeInputEvent* e) override
    { ++calls; event = *e; bounds = b; state = s; return true; }
};
struct Predicate : Event
{
    bool answer = true;
    int calls = 0, lastType = 0;
    std::function<void()> match;
    bool matches(System*, const NodeInputEvent* e) override
    { ++calls; lastType = e->type; if (match) match(); return answer; }
};
struct Timeout : TimeoutActionNode
{
    void bind(Action* a, float t) { m_action = a; m_timeout = t; }
    void setElapsed(float v) { m_elapsed = v; }
    float elapsed() const { return m_elapsed; }
};
struct Cull : CullActionNode
{
    void bind(Action* a, unsigned char t, int d) { m_action = a; m_eventType = t; m_eventData = d; }
};
struct CullEvent : CullEventActionNode
{
    void bind(Action* a, Event* e) { m_action = a; m_event = e; }
};
struct CullBoth : CullVariableAndEventActionNode
{
    void bind(Action* a, Data* d, Event* e) { m_action = a; m_variable = d; m_event = e; }
};
struct EventTimeout : CullEventTimeoutActionNode
{
    void bind(Action* a, Event* e, float t) { m_action = a; m_event = e; m_timeout = t; }
    float elapsed() const { return m_elapsed; }
};
struct Toggle : ToggleVariableAction { void bind(Data* d) { m_variable = d; } };
struct Modify : ModifyVariableAction
{ void bind(Data* d, float change, float limit) { m_variable = d; m_modify = change; m_limit = limit; } };
struct StringAction : SetStringAction
{ void bind(Data* dest, Data* src) { m_variable = dest; m_data = src; } };
struct ArrayAction : SetVariableArrayAction
{ void bind(Data* dest, Data* src, Data* i) { m_variable = dest; m_data = src; m_index = i; } };
struct Sinus : SetVariableSinusAction
{ void bind(Data* dest, Data* src) { m_variable = dest; m_data = src; } };
struct Movement : SinMoveEffect
{ void bind(Data* length, Data* direction) { m_length = length; m_direction = direction; } };
struct DrawSink : Effect
{
    Rect shifted{};
    int calls = 0, character = 0, index = 0;
    FontHandle font = 0;
    TextureHandle texture = 0;
    RenderContext* context = nullptr;
    bool drawCharacter(System*, int c, FontHandle f, int i, Quad* q, RenderContext* r) override
    { ++calls; character = c; font = f; index = i; context = r; if (q->clip) shifted = *q->clip; return false; }
    bool drawTexture(System*, TextureHandle t, Quad* q, RenderContext* r) override
    { ++calls; texture = t; context = r; if (q->clip) shifted = *q->clip; return false; }
};
template<class Member> void slot(Member member, unsigned int peOffset)
{ CHECK(native_dispatch::VirtualMember::decode(member).slot() == peOffset / 4 + 1); }
template<class T, class Base> void descriptor(const char* name)
{
    TypeDescriptor* type = T::getClassType();
    CHECK(TypeDescriptor::find(name) == type);
    CHECK(type->getBaseType() == Base::getClassType());
    CHECK(type->getInstanceSize() == sizeof(T));
    CHECK(type->getInstanceCount() == 0);
    type->removeInstance(); CHECK(type->getInstanceCount() == -1);
    type->addInstance();
    RuntimeObject* object = type->create();
    CHECK(object && object->getType() == type && object->getObjectSize() == sizeof(T));
    CHECK(type->getInstanceCount() == 0); // Direct factory does not count.
    delete object;
    object = nullptr;
    CHECK(createRuntimeObject(object, type) && type->getInstanceCount() == 1);
    CHECK(destroyRuntimeObject(object) && !object && type->getInstanceCount() == 0);
}
void virtualOrder()
{
    slot(&TimeoutActionNode::updateSelf, 0x64); slot(&TimeoutActionNode::dispatchEvent, 0x6c);
    slot(&CullActionNode::visit0x34, 0x34); slot(&CullActionNode::dispatchEvent, 0x6c);
    slot(&CullEventActionNode::dispatchEvent, 0x6c);
    slot(&CullVariableAndEventActionNode::dispatchEvent, 0x6c);
    slot(&CullEventTimeoutActionNode::updateSelf, 0x64); slot(&CullEventTimeoutActionNode::dispatchEvent, 0x6c);
    slot(&SizeStyle::drawText, 0x4c); slot(&SingleLineSizeStyle::drawText, 0x4c); slot(&RowDistanceStyle::drawText, 0x4c);
    slot(&SinMoveEffect::drawCharacter, 0x4c); slot(&SinMoveEffect::drawTexture, 0x50);
    slot(&SetStringAction::execute, 0x40); slot(&ToggleVariableAction::execute, 0x40);
    slot(&ModifyVariableAction::execute, 0x40); slot(&SetVariableArrayAction::execute, 0x40);
    slot(&SetVariableSinusAction::onCreate, 0x28); slot(&SetVariableSinusAction::visit0x34, 0x34);
    slot(&TypeDescriptor::addInstance, 0x10); slot(&TypeDescriptor::removeInstance, 0x14);
    slot(&TypeDescriptor::getInstanceCount, 0x18); slot(&TypeDescriptor::getInstanceSize, 0x1c);
}
void timers()
{
    Recorder action, replacement;
    Rect bounds{1, 2, 3, 4, 5}; NodeState state{1, 1}; NodeInputEvent event{1, 0, 1.9f, 0, 0};
    Timeout timer; timer.bind(&action, 1.0f);
    CHECK(timer.updateSelf(nullptr, &state, &bounds, 0.4f) && timer.elapsed() == 0.4f && !action.calls);
    CHECK(timer.updateSelf(nullptr, &state, &bounds, 0.6f) && timer.elapsed() == 0 && action.calls == 1);
    CHECK(action.event.type == 0 && action.event.index == 0 && action.event.first == 0 && action.event.field10 == 0);
    CHECK(action.bounds == &bounds && action.state == &state);
    CHECK(!timer.dispatchEvent(nullptr, &bounds, &state, &event) && action.calls == 1);
    CHECK(timer.updateSelf(nullptr, &state, &bounds, std::numeric_limits<float>::quiet_NaN()) && action.calls == 1);
    Timeout unbound; unbound.bind(nullptr, 0); CHECK(unbound.updateSelf(nullptr, &state, &bounds, 0));
    Recorder preciseAction;
    Timeout precise; precise.bind(&preciseAction, 1.0f); precise.setElapsed(1.0f);
    // BF2.exe 0x008309FC stores the rounded sum but 0x008309FF compares the retained value.
    CHECK(precise.updateSelf(nullptr, &state, &bounds, -std::ldexp(1.0f, -25)));
#if defined(BF2X87_CLIENT_FLOAT)
    // PC24 rounds the halfway sum 1 - 2^-25 to one before both the store and comparison.
    CHECK(precise.elapsed() == 0.0f && preciseAction.calls == 1);
#else
    CHECK(precise.elapsed() == 1.0f && preciseAction.calls == 0);
#endif
    CHECK(precise.updateSelf(nullptr, &state, &bounds, 0) && preciseAction.calls == 1);
    Cull cull; cull.bind(&action, 1, 1);
    CHECK(cull.dispatchEvent(nullptr, &bounds, &state, &event) && action.calls == 2);
    event.type = 257; CHECK(cull.dispatchEvent(nullptr, &bounds, &state, &event)); // Only the low byte is tested.
    event.first = -1.1f; CHECK(!cull.dispatchEvent(nullptr, &bounds, &state, &event));
    cull.bind(&action, 1, std::numeric_limits<int>::min());
    event.first = std::numeric_limits<float>::infinity(); CHECK(cull.dispatchEvent(nullptr, &bounds, &state, &event));
    Predicate predicate; CullEvent ce;
    ce.bind(nullptr, &predicate); CHECK(!ce.dispatchEvent(nullptr, &bounds, &state, &event) && !predicate.calls);
    ce.bind(&action, &predicate);
    predicate.match = [&] { ce.bind(&replacement, &predicate); };
    CHECK(ce.dispatchEvent(nullptr, &bounds, &state, &event) && replacement.calls == 1);
    Sample variable; CullBoth both; predicate.match = nullptr;
    both.bind(&action, &variable, &predicate); variable.value = 0;
    int oldMatches = predicate.calls;
    CHECK(!both.dispatchEvent(nullptr, &bounds, &state, &event) && predicate.calls == oldMatches);
    variable.value = std::numeric_limits<float>::quiet_NaN();
    variable.sample = [&] { both.bind(&replacement, &variable, &predicate); };
    CHECK(both.dispatchEvent(nullptr, &bounds, &state, &event) && replacement.calls == 2);
    EventTimeout timeout; predicate.answer = false; timeout.bind(&action, &predicate, 1.0f);
    const int oldCalls = action.calls;
    CHECK(timeout.updateSelf(nullptr, &state, &bounds, 0.5f) && timeout.elapsed() == 0.5f && predicate.lastType == 22);
    predicate.answer = true;
    CHECK(!timeout.dispatchEvent(nullptr, &bounds, &state, &event) && timeout.elapsed() == 0);
    CHECK(timeout.updateSelf(nullptr, &state, &bounds, 0.5f) && timeout.elapsed() == 0.5f);
    predicate.answer = false;
    CHECK(timeout.updateSelf(nullptr, &state, &bounds, 0.5f) && timeout.elapsed() == 0 && action.calls == oldCalls + 1);
}
void variables()
{
    Sample data, other, index;
    Toggle toggle; toggle.bind(&data);
    for (float value : {0.0f, -0.0f, 3.0f, std::numeric_limits<float>::quiet_NaN()})
    { data.value = value; CHECK(!toggle.execute(nullptr, nullptr, nullptr, nullptr)); CHECK(data.value == (value == 0 ? 1 : 0)); }
    data.value = 0;
    data.sample = [&] { toggle.bind(&other); };
    CHECK(!toggle.execute(nullptr, nullptr, nullptr, nullptr) && other.sets == 1 && other.value == 1);
    data.sample = nullptr;
    Modify modify;
    data.value = 3; modify.bind(&data, -2, 2); modify.execute(nullptr, nullptr, nullptr, nullptr); CHECK(data.value == 2);
    data.value = 1; modify.bind(&data, 2, 2); modify.execute(nullptr, nullptr, nullptr, nullptr); CHECK(data.value == 2);
    data.value = 1; modify.bind(&data, 10, 100);
    data.sample = [&] { modify.bind(&other, 2, 100); };
    modify.execute(nullptr, nullptr, nullptr, nullptr); CHECK(other.value == 3);
    data.sample = nullptr;
    data.value = 1; modify.bind(&data, std::numeric_limits<float>::quiet_NaN(), 2);
    modify.execute(nullptr, nullptr, nullptr, nullptr); CHECK(std::isnan(data.value));
    StringAction string; string.bind(&data, &other); other.text = "abc";
    CHECK(!string.execute(nullptr, nullptr, nullptr, nullptr) && data.assigned == "abc");
    other.text.assign(1100, 'a'); string.execute(nullptr, nullptr, nullptr, nullptr); CHECK(data.assigned.size() == 1023);
    ArrayAction array; data.value = 7; index.value = -2.9f; array.bind(&other, &data, &index);
    CHECK(!array.execute(nullptr, nullptr, nullptr, nullptr) && other.element == -2 && other.value == 7);
    OtherSample replacement;
    Sample ignoredIndex; ignoredIndex.value = 9;
    array.bind(&other, &data, &index);
    data.sample = [&] { array.bind(&replacement, &data, &ignoredIndex); };
    array.execute(nullptr, nullptr, nullptr, nullptr);
    CHECK(!replacement.called && replacement.sets == 1 && replacement.element == -2 && replacement.value == 7);
    CHECK(ignoredIndex.gets == 0); // Saved index receiver and saved destination implementation.
    data.sample = nullptr;
    Sinus sinus; sinus.bind(&data, &other); other.value = 4; data.value = 0;
    NodeInputEvent event{22, 0, 0.01f, 0, 0};
    CHECK(sinus.onCreate(nullptr)); CHECK(warnings == 1);
    CHECK(!sinus.execute(nullptr, nullptr, nullptr, &event) && data.value == 1);
}
void movement()
{
    Movement move; Sample length, direction, replacement;
    length.value = 4; direction.value = 0; replacement.value = 8;
    std::vector<int> order;
    direction.sample = [&] { order.push_back(1); move.bind(&replacement, &direction); };
    replacement.sample = [&] { order.push_back(2); };
    move.bind(&length, &direction);
    DrawSink sink;
    RenderContext parent{nullptr, &sink, 0, 0, 0, 0, 0};
    RenderContext context{&parent, &move, 0, 0, 0, 0, 0};
    Rect bounds{2, 3, 5, 6, 7}, clip{10, 20, 30, 40, 50};
    Quad quad(&bounds, &clip);
    CHECK(!move.drawTexture(nullptr, 17, &quad, &context));
    CHECK(order == std::vector<int>({1, 2}) && length.gets == 0);
    CHECK(quad.clip == &clip && sink.shifted.x == 2 && sink.shifted.y == 20 && sink.shifted.z == 50);
    CHECK(quad.corners[0].x == -6 && quad.corners[0].y == 3 && sink.texture == 17 && sink.context == &parent);
    direction.sample = nullptr; move.bind(&length, &direction); context.field18 = 0.5f;
    Quad glyph(&bounds, nullptr);
    CHECK(!move.drawCharacter(nullptr, 65, 19, 23, &glyph, &context));
    const double offset = -4.0 * (1 - std::sin(0.5 * 1.57075f));
    CHECK(std::fabs(glyph.corners[0].x - (2 + offset)) < 0.00001);
    CHECK(sink.character == 65 && sink.font == 19 && sink.index == 23);
}
}
int main()
{
    virtualOrder(); timers(); variables(); movement();
    descriptor<TimeoutActionNode, ActionNode>("TimeoutActionNode");
    descriptor<CullActionNode, ActionNode>("CullActionNode");
    descriptor<CullEventActionNode, ActionNode>("CullEventActionNode");
    descriptor<CullVariableAndEventActionNode, ActionNode>("CullVariableAndEventActionNode");
    descriptor<CullEventTimeoutActionNode, CullEventActionNode>("CullEventTimeoutActionNode");
    descriptor<SetStringAction, Action>("SetStringAction");
    descriptor<ToggleVariableAction, Action>("ToggleVariableAction");
    descriptor<ModifyVariableAction, Action>("ModifyVariableAction");
    descriptor<SetVariableArrayAction, SetVariableAction>("SetVariableArrayAction");
    descriptor<SetVariableSinusAction, SetVariableSineAction>("SetVariableSinusAction");
    descriptor<SinMoveEffect, MoveEffect>("SinMoveEffect");
    std::printf("BFMeme actions: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
