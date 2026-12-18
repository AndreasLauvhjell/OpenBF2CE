// [TEMP] Content-free observers for BF2.exe menu descriptors and state transitions.
#include "../BF2/Menu/BfMenuEffects.h"
#include "../BF2/Menu/BfAddSubEffectNode.h"
#include "../BF2/Menu/BfLocaleData.h"
#include "../BF2/Menu/BfRectangle.h"
#include "../BF2/Menu/BfGameMenu/BfListBoxNode.h"
#include "../BF2/Menu/BfEditNodeInt.h"
#include "../BF2/Menu/BfEditData.h"
#include "../BF2/Menu/BfListBoxData.h"
#include "../BF2/Menu/BfNewListBoxNode.h"
#include "../BF2/Menu/BfMenuHelpers.h"
#include "../BF2/Menu/Bf2ButtonNode.h"
#include "../BF2/Menu/Bf2ObjectMarkerNode.h"
#include "../BF2/Menu/Bf2EditNode.h"
#include "../BF2/External/BFMeme/Action.h"
#include "../BF2/External/BFMeme/Function.h"
#include "../BF2/External/BFMeme/Tree.h"
#include "../BF2/External/BFMeme/Stream.h"
#include "../BF2/External/BFMeme/TypeDescriptor.h"
#include "../BF2/External/BFMeme/NativeSavedDispatch.h"
#include "../BF2/IO/Localization/ExcelLexicon.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <string>
#include <vector>
using namespace dice::meme;
namespace {
int checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
[[noreturn]] void unrelated() { std::fputs("unexpected unrelated menu collaborator\n", stderr); std::abort(); }
}
// [TEMP] Unrelated HUD suffix and persistence paths abort if reached.
namespace dice { namespace meme {
TypeDescriptor* Bf2EditNode::getClassType() { unrelated(); }
TypeDescriptor* Bf2ButtonNode::getClassType() { unrelated(); }
TypeDescriptor* Bf2ObjectMarkerNode::getClassType() { unrelated(); }
bool Bf2ButtonNode::releasePointerForHud() { unrelated(); }
bool Bf2ObjectMarkerNode::clearShowFlagsForHud() { unrelated(); }
TypeDescriptor* Tree::getClassType() { unrelated(); }
TypeDescriptor* Function::getClassType() { unrelated(); }
bool saveNamedObject(System*, Object*&) { unrelated(); }
} }
namespace dice { namespace hfe { namespace io {
IBase* lexicon = nullptr;
IBase* inputDeviceManager = nullptr;
} } }
namespace {
struct Surface : System
{
    Surface() : System(100, 100) {}
    struct Drawing { float x[4], y[4]; Color color[4]; const Rect* clip; };
    std::vector<Drawing> draws;
    int characters = 0;
    bool accept = true;
    std::string loaded;
    std::function<void()> drawing;
    void point(float x, float y) { m_pointerX = x; m_pointerY = y; }
    bool drawTexture(TextureHandle, Quad* quad) override
    {
        Drawing record; record.clip = quad->clip;
        for (int i = 0; i != 4; ++i) {
            record.x[i] = quad->corners[i].x; record.y[i] = quad->corners[i].y;
            record.color[i] = quad->corners[i].color;
        }
        draws.push_back(record);
        if (drawing) drawing();
        return accept;
    }
    bool drawCharacter(int, FontHandle, Quad* quad) override { ++characters; return drawTexture(0, quad); }
    bool getGlyphMetrics(int, FontHandle, GlyphMetrics* out) override { *out = {1, 2, 1, 5, 0}; return false; }
    float getFontHeight(FontHandle) override { return 6; }
    TextureHandle loadTexture(const char* name, bool menu) override { CHECK(menu); loaded = name; return 31; }
};
struct Sample : Data
{
    float value = 0;
    int reads = 0, writes = 0;
    std::function<void()> reading, writing;
    float getFloat(System*) override { ++reads; if (reading) reading(); return value; }
    bool setFloat(System*, float v) override { ++writes; value = v; if (writing) writing(); return false; }
};
struct SetterA : Sample { bool setFloat(System*, float v) override { ++writes; value = v + 1; return false; } };
struct SetterB : Sample { bool setFloat(System*, float v) override { ++writes; value = v + 100; return false; } };
struct Leaf : Node { int paints = 0; void paintSelf(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override { ++paints; } };
struct Cull : CullVariableNode { void bind(Data* a, Data* b) { m_variable = a; m_data = b; } };
struct Mult : BfMultiplyColorEffect
{ void bind(Data* r, Data* g, Data* b, Data* a) { m_red = r; m_green = g; m_blue = b; m_alpha = a; } void green(Data* g) { m_green = g; } };
struct Mult2 : BfMultiplyColorEffect2
{ void bind(Data* a) { m_alpha = a; m_color = {0.5f, 0.25f, 0.75f, 0.5f}; } };
template<class T> struct Timed : T
{
    void bind(Data* value, Data* end, Data* startTime, Data* percent, Data* endTime, Data* delay, Data* up, Data* go)
    { this->m_value = value; this->m_endValue = end; this->m_startTime = startTime; this->m_startPercentage = percent;
      this->m_endTime = endTime; this->m_delay = delay; this->m_up = up; this->m_go = go; }
    void destination(Data* value) { this->m_value = value; }
    float elapsed() { return this->m_elapsed; }
    float delay() { return this->m_delayLeft; }
    bool initializing() { return this->m_initialize; }
};
struct ActionSink : Action
{
    int calls = 0;
    NodeInputEvent event{};
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent* input) override { ++calls; event = *input; return false; }
};
struct Next : Timed<BfAddSubNextEffectNode> { void action(Action* a) { m_nextAction = a; } };
struct LocaleOwner : BfLocaleData
{
    void valid(Data* data) { m_valid = data; }
    int translated() { return m_translated; } int registered() { return m_registered; }
    void count(int n) { m_translated = n; }
};
struct LocaleStrings : BfLocaleStringData
{
    void bind(Data* valid, Data* id, Data* owner) { m_valid = valid; m_stringId = id; m_locale = owner; }
    void cached(std::wstring text) { m_text = text; }
};
struct LocaleNode : BfLocaleNode { void owner(Data* owner) { m_locale = owner; } int stable() { return m_stable; } };
struct Lexicon : dice::hfe::io::ILexicon
{
    mutable int calls = 0;
    std::wstring answer = L"localized";
    void addRef() override { unrelated(); } int getRef() override { unrelated(); }
    int release() override { unrelated(); } void* queryInterface(unsigned int) const override { unrelated(); }
    bool load(const std::string&) override { unrelated(); }
    std::wstring getString(const std::string& key) const override { CHECK(key == "key"); ++calls; return answer; }
};
struct Edit : BfEditNodeInt
{
    void bind(Data* text, Data* value) { m_integerString = text; m_integerValue = value; }
    void focus(bool value) { m_integerFocused = value; }
    bool focused() { return m_integerFocused; }
    void cursor(int value) { m_integerCursor = value; }
    int cursor() { return m_integerCursor; }
    int first() { return m_integerFirstVisible; }
    float cached() { return m_integerCachedValue; }
    void limits(int lo, int hi) { m_integerMinimum = lo; m_integerMaximum = hi; }
    void slow(bool value) { m_integerSlowBlink = value; }
    void refresh(bool value) { m_integerRefresh = value; }
};
struct Selection : BfNewListBoxNode
{
    using BfNewListBoxNode::ensureSelectionVisible;
    void data(BfListBoxData* data) { m_data = data; }
    int first() { return m_firstRow; }
};
struct Properties : Stream
{
    std::vector<std::string> labels;
    int stop = -1;
    bool accept(const char* label) { labels.push_back(label); return int(labels.size()) != stop; }
    bool streamNode0x88(System*, Node*&, const char* n, TypeDescriptor*) override { return accept(n); }
    bool streamData(System*, Data*&, const char* n, TypeDescriptor*) override { return accept(n); }
    bool streamAction(System*, Action*&, const char* n, TypeDescriptor*) override { return accept(n); }
    bool streamFloat(float*, const char* n) override { return accept(n); }
    bool streamInt(int*, const char* n) override { return accept(n); }
    bool streamFont(System*, FontHandle*, const char* n) override { return accept(n); }
    bool streamBool(bool*, const char* n) override { return accept(n); }
};
template<class T, class Base> void descriptor(const char* name)
{
    TypeDescriptor* type = T::getClassType();
    CHECK(TypeDescriptor::find(name) == type && type->getBaseType() == Base::getClassType());
    CHECK(type->getInstanceCount() == 0 && type->getInstanceSize() == sizeof(T));
    RuntimeObject* direct = type->create(); CHECK(direct && direct->getType() == type && direct->getObjectSize() == sizeof(T));
    CHECK(type->getInstanceCount() == 0); delete direct;
    type->removeInstance(); CHECK(type->getInstanceCount() == -1); type->addInstance();
    RuntimeObject* object = nullptr; CHECK(createRuntimeObject(object, type));
    CHECK(type->getInstanceCount() == 1); CHECK(destroyRuntimeObject(object));
    CHECK(!object && type->getInstanceCount() == 0);
}
template<class Member> void slot(Member member, unsigned int pe)
{ CHECK(native_dispatch::VirtualMember::decode(member).slot() == pe / 4 + 1); }
void testDescriptors()
{
    descriptor<CullVariableNode, Node>("dice::meme::CullVariableNode");
    descriptor<BfRectangle, Node>("dice::meme::BfRectangle");
    descriptor<BfListBoxNode, Node>("dice::meme::BfListBoxNode");
    descriptor<BfMultiplyColorEffect, ColorEffect>("dice::meme::BfMultiplyColorEffect");
    descriptor<BfMultiplyColorEffect2, ColorEffect>("dice::meme::BfMultiplyColorEffect2");
    descriptor<BfAddSubEffectNode, EffectNode>("dice::meme::BfAddSubEffectNode");
    descriptor<BfAddSubNextEffectNode, EffectNode>("dice::meme::BfAddSubNextEffectNode");
    descriptor<BfLocaleNode, Node>("dice::meme::BfLocaleNode");
    descriptor<BfLocaleData, Data>("dice::meme::BfLocaleData");
    descriptor<BfLocaleStringData, Data>("dice::meme::BfLocaleStringData");
    descriptor<BfEditNodeInt, BfEditNode>("dice::meme::BfEditNodeInt");
    slot(&CullVariableNode::paint, 0x54); slot(&CullVariableNode::streamProperties, 0x30);
    slot(&BfRectangle::paintSelf, 0x68); slot(&BfAddSubNextEffectNode::updateSelf, 0x64);
    slot(&BfEditNodeInt::onEvent1, 0x74); slot(&BfEditNodeInt::onEvent4, 0x80);
    slot(&BfEditNodeInt::streamProperties, 0x30); slot(&BfLocaleStringData::getCharacter, 0x64);
    slot(&BfMultiplyColorEffect::drawCharacter, 0x4C); slot(&BfMultiplyColorEffect2::drawTexture, 0x50);
}
void testEffects(Surface& surface, const Rect& bounds, const NodeState& state)
{
    Sample a, b, replacement; a.value = b.value = 2; replacement.value = 8;
    Cull cull; Leaf leaf; cull.setChild(0, &leaf); cull.bind(&a, &b);
    a.reading = [&] { cull.bind(&a, &replacement); };
    cull.paint(&surface, &state, &bounds, nullptr, nullptr); CHECK(leaf.paints == 1);
    cull.paint(&surface, &state, &bounds, nullptr, nullptr); CHECK(leaf.paints == 1);
    a.reading = {}; cull.bind(nullptr, &b); cull.paint(&surface, &state, &bounds, nullptr, nullptr); CHECK(leaf.paints == 2);
    a.value = b.value = std::numeric_limits<float>::quiet_NaN(); cull.bind(&a, &b);
    cull.paint(&surface, &state, &bounds, nullptr, nullptr); CHECK(leaf.paints == 2);
    Mult mult; Sample red, green, blue, alpha;
    red.value = 0.5f; green.value = 0.25f; blue.value = 0.75f; alpha.value = 0.5f;
    mult.bind(&red, nullptr, &blue, &alpha); red.reading = [&] { mult.green(&green); };
    Quad quad(&bounds, nullptr); RenderContext context{};
    CHECK(mult.drawTexture(&surface, 0, &quad, &context));
    CHECK(surface.draws.back().color[0].r == 0.25f && surface.draws.back().color[0].g == 0.0625f);
    CHECK(surface.draws.back().color[0].a == 0.25f);
    Mult2 second; second.bind(&alpha); Quad secondQuad(&bounds, nullptr);
    CHECK(second.drawCharacter(&surface, 'x', 0, 0, &secondQuad, &context));
    CHECK(surface.draws.back().color[0].r == 0.5f && surface.draws.back().color[0].a == 0.5f);
    surface.draws.clear(); context.field0c = 0.5f;
    surface.drawing = [&] { context.field0c = 1; };
    paintBorderRectangle(&surface, &state, &bounds, &bounds, &context, 30);
    CHECK(surface.draws.size() == 7); CHECK(surface.draws[0].color[0].a == 0.2f);
    CHECK(surface.draws[2].color[0].a == 0.5f && surface.draws[0].clip == nullptr);
    CHECK(surface.draws[1].y[0] == surface.draws[1].y[2]);
    CHECK(surface.draws[2].y[2] == bounds.y + 2);
    surface.drawing = {};
    const float edge[2] = {bounds.x, bounds.y}; CHECK(pointInRectangle(edge, &bounds));
    const float outside[2] = {bounds.x - 1, bounds.y}; CHECK(!pointInRectangle(outside, &bounds));
    const float nan[2] = {std::numeric_limits<float>::quiet_NaN(), bounds.y}; CHECK(pointInRectangle(nan, &bounds));
    CHECK(loadMenuTexture(&surface, std::string("synthetic")) == 31 && surface.loaded == "synthetic");
}
template<class T> void interpolation(Surface& surface, const Rect& bounds, const NodeState& state)
{
    T node; CHECK(!node.updateSelf(&surface, &state, &bounds, 1));
    Sample value, end, start, percentage, finish, delay, up, go;
    end.value = 8; start.value = finish.value = 1; percentage.value = 0.5f; go.value = 1;
    node.bind(&value, &end, &start, &percentage, &finish, &delay, &up, &go);
    CHECK(node.updateSelf(&surface, &state, &bounds, 0.5f)); CHECK(value.value == 2);
    CHECK(node.updateSelf(&surface, &state, &bounds, 0.5f)); CHECK(value.value == 4);
    CHECK(node.updateSelf(&surface, &state, &bounds, 1)); CHECK(value.value == 8 && go.value == 0);
    CHECK(node.updateSelf(&surface, &state, &bounds, 1)); CHECK(node.initializing() && node.elapsed() == 0);
    CHECK(up.reads == 4); delay.value = 0.5f; go.value = 1;
    CHECK(node.updateSelf(&surface, &state, &bounds, 0.25f)); CHECK(node.elapsed() == 0 && node.delay() == 0.25f);
    CHECK(node.updateSelf(&surface, &state, &bounds, 0.25f)); CHECK(node.elapsed() == 0 && node.delay() == 0);
    CHECK(node.updateSelf(&surface, &state, &bounds, std::numeric_limits<float>::quiet_NaN()));
    CHECK(value.value == 8 && go.value == 0);
}
void testInterpolation(Surface& surface, const Rect& bounds, const NodeState& state)
{
    interpolation<Timed<BfAddSubEffectNode>>(surface, bounds, state);
    interpolation<Timed<BfAddSubNextEffectNode>>(surface, bounds, state);
    Next next; ActionSink action; Sample end, start, percentage, finish, delay, up, go;
    SetterA original; SetterB replacement;
    end.value = 8; start.value = finish.value = 1; percentage.value = 0.5f; go.value = 1;
    next.bind(&original, &end, &start, &percentage, &finish, &delay, &up, &go); next.action(&action);
    CHECK(next.updateSelf(&surface, &state, &bounds, 0.5f));
    end.reading = [&] { next.destination(&replacement); };
    CHECK(next.updateSelf(&surface, &state, &bounds, 2));
    CHECK(replacement.value == 9 && replacement.writes == 1); // retained A implementation, live B receiver
    CHECK(action.calls == 1 && action.event.type == 1 && action.event.index == 0);
}
void testLocale(Surface& surface, const Rect& bounds, const NodeState& state)
{
    Lexicon lexicon; dice::hfe::io::lexicon = &lexicon;
    LocaleOwner owner; LocaleNode node; LocaleStrings text; Sample valid; StringData key("key");
    owner.valid(&valid); text.bind(&valid, &key, &owner); node.owner(&owner);
    CHECK(text.getCharacter(&surface, 0) == 'l' && lexicon.calls == 1 && owner.translated() == 1);
    CHECK(text.getCharacter(&surface, 1) == 'o' && owner.translated() == 1);
    Properties properties; CHECK(text.streamProperties(&surface, &properties));
    CHECK(properties.labels == std::vector<std::string>({"Locale", "Valid", "String Id"}));
    CHECK(owner.registered() == 1); CHECK(text.streamProperties(&surface, &properties) && owner.registered() == 1);
    for (int i = 0; i != 10; ++i) CHECK(node.updateSelf(&surface, &state, &bounds, 0));
    CHECK(valid.writes == 0 && node.stable() == 9);
    CHECK(node.updateSelf(&surface, &state, &bounds, 0)); CHECK(valid.value == 1);
    owner.count(3); CHECK(node.updateSelf(&surface, &state, &bounds, 0) && node.stable() == 10);
    CHECK(node.updateSelf(&surface, &state, &bounds, 0) && node.stable() == 11);
    text.cached(L"\\n"); CHECK(text.getCharacter(&surface, 0) == 10); CHECK(text.getCharacter(&surface, 1) == 13);
    CHECK(text.getCharacter(&surface, 2) == 0);
    CHECK(text.setString(&surface, "key") && valid.value == 0 && owner.translated() == 0);
    CHECK(text.setFloat(&surface, 12.5f)); char formatted[32]; key.getString(&surface, formatted, 32);
    CHECK(std::string(formatted) == "12.5000000");
    dice::hfe::io::lexicon = nullptr;
}
void testEdit(Surface& surface, const Rect& bounds, const NodeState& state)
{
    Edit edit; StringData text("12"); Sample value; value.value = 12;
    edit.bind(&text, &value); edit.focus(true); edit.cursor(1); edit.refresh(false);
    CHECK(!edit.onEvent4(&surface, &bounds, &state, 'x', 1, 1));
    CHECK(edit.onEvent4(&surface, &bounds, &state, '7', 1, 1)); CHECK(value.value == 172 && edit.cursor() == 2);
    CHECK(edit.onEvent1(&surface, &bounds, &state, 15, 1, 1)); CHECK(value.value == 12 && edit.cursor() == 1);
    edit.slow(true); CHECK(!edit.onEvent4(&surface, &bounds, &state, '3', 1, 1));
    CHECK(edit.onEvent4(&surface, &bounds, &state, '3', 1, 1)); CHECK(value.value == 132);
    edit.focus(false); edit.limits(0, 100); value.value = 150;
    CHECK(edit.updateSelf(&surface, &state, &bounds, 0.5f)); CHECK(value.value == 100);
    char buffer[32]; text.getString(&surface, buffer, 32); CHECK(std::string(buffer) == "100");
    edit.focus(true); surface.lockPointer();
    CHECK(!dispatchNodeEvent16(&edit, &surface, &bounds, &state)); CHECK(!edit.focused() && surface.getLockCount() == 0);
    Properties props; CHECK(edit.streamProperties(&surface, &props));
    CHECK(props.labels == std::vector<std::string>({"Next node", "Font", "Int", "String", "Min value (-1 = no limit)",
                                                   "Max value (-1 = no limit)", "Select action", "Editbox data", "Focus"}));
    edit.focus(true); edit.cursor(0); surface.draws.clear(); edit.paintSelf(&surface, &state, &bounds, nullptr, nullptr);
    CHECK(surface.characters > 0 && !surface.draws.empty());
}
void testCells(Surface& surface, const NodeState& state)
{
    BfListBoxData data;
    float r = 3, g = 4, b = 5, a = 6; data.getCellColor(0, 0, &r, &g, &b, &a); CHECK(r == 3 && a == 6);
    CHECK(!data.isImageCell(0, 0) && data.getCellImageX(0, 0) == 0);
    CHECK(data.getCellField064(0, 0) == 0 && data.getCellField068(0, 0) == 1);
    CHECK(data.addColumn(20, true, false));
    CHECK(data.appendCell(0, "synthetic", 0.25f, 0.5f, 0.75f, 1, 13));
    data.getCellColor(0, 0, &r, &g, &b, &a); CHECK(r == 0.25f && g == 0.5f && b == 0.75f && a == 1);
    CHECK(data.getCellField064(0, 0) == 13 && data.getCellField068(0, 0) == 1);
    CHECK(data.appendImageCell(0, 3, 10, 12, 7, 8, 1, 1, 1, 1));
    CHECK(data.isImageCell(0, 1) && data.getCellImageX(0, 1) == 7);
    CHECK(!data.isImageCell(~0u, 0) && data.getCellField068(0, ~0u) == 1);
    Selection selection; selection.data(&data); data.setRow(1);
    const Rect bounds = {0, 0, 100, 17, 0};
    CHECK(!selection.ensureSelectionVisible(&surface, &bounds, &state)); CHECK(selection.first() == 3);
}
void testProperties(Surface& surface)
{
    BfAddSubNextEffectNode next;
    Properties properties; properties.stop = 4;
    CHECK(!next.streamProperties(&surface, &properties));
    CHECK(properties.labels == std::vector<std::string>({"Next node", "Value", "End value", "Start time"}));
    Properties complete; CHECK(next.streamProperties(&surface, &complete));
    CHECK(complete.labels == std::vector<std::string>({"Next node", "Value", "End value", "Start time", "Start percentage",
                                                       "End time", "Delay", "Up", "Next action", "Go"}));
    BfMultiplyColorEffect color; Properties colorProperties; colorProperties.stop = 2;
    CHECK(!color.streamProperties(&surface, &colorProperties));
    CHECK(colorProperties.labels == std::vector<std::string>({"Red", "Green"}));
    BfLocaleData locale; Properties localeProperties;
    CHECK(locale.streamProperties(&surface, &localeProperties)); CHECK(localeProperties.labels == std::vector<std::string>({"Valid"}));
}
}
int main()
{
    testDescriptors(); Surface surface; const Rect bounds = {2, 3, 100, 20, 0}; const NodeState state = {1, 1};
    testEffects(surface, bounds, state); testInterpolation(surface, bounds, state);
    testLocale(surface, bounds, state); testEdit(surface, bounds, state); testCells(surface, state); testProperties(surface);
    std::printf("menu helper checks: %d, failures: %d\n", checks, failures);
    return failures ? 1 : 0;
}
