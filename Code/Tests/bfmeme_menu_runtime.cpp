// [TEMP] [CHOSEN, not recovered] Match the fixture's supported image and platform.
#if !DEDICATED && !defined(_WIN32)
// [TEMP] Content-free observers for BF2.exe menu buttons, pictures and sliders.
#include "../BF2/Menu/VariablePictureNode.h"
#include "../BF2/Menu/Bf2SinMoveEffect.h"
#include "../BF2/Menu/BfSliderNode.h"
#include "../BF2/Menu/Bf2SliderNode.h"
#include "../BF2/Menu/BfButtonNode.h"
#include "../BF2/Menu/BfTransformNodeSize.h"
#include "../BF2/Menu/LocaleStringData.h"
#include "../BF2/Menu/Bf2ButtonNode.h"
#include "../BF2/Menu/Bf2ObjectMarkerNode.h"
#include "../BF2/Menu/Bf2EditNode.h"
#include "../BF2/External/BFMeme/Action.h"
#include "../BF2/External/BFMeme/Data.h"
#include "../BF2/External/BFMeme/Function.h"
#include "../BF2/External/BFMeme/Tree.h"
#include "../BF2/External/BFMeme/Stream.h"
#include "../BF2/External/BFMeme/System.h"
#include "../BF2/External/BFMeme/StateEffectNodes.h"
#include "../BF2/External/BFMeme/TypeDescriptor.h"
#include "../BF2/External/BFMeme/Quad.h"
#include "../BF2/External/BFMeme/NativeSavedDispatch.h"
#include "../BF2/IO/Input/Input.h"
#include "../BF2/Platform/X87Compat.h"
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
[[noreturn]] void unrelated()
{ std::fputs("unexpected unrelated menu collaborator\n", stderr); std::abort(); }
}
// [TEMP] Unrelated HUD suffixes and persistence abort if exercised.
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
namespace dice { namespace hfe { namespace io { IBase* inputDeviceManager = nullptr; } } }
namespace {
template<class Member> void slot(Member member, unsigned int pe)
{ CHECK(native_dispatch::VirtualMember::decode(member).slot() == pe / 4 + 1); }
template<class T, class Base> void descriptor(const char* name)
{
    TypeDescriptor* type = T::getClassType();
    CHECK(TypeDescriptor::find(name) == type && type->getBaseType() == Base::getClassType());
    CHECK(type->getInstanceSize() == sizeof(T) && type->getInstanceCount() == 0);
    RuntimeObject* direct = type->create();
    CHECK(direct && direct->getType() == type && type->getInstanceCount() == 0);
    delete direct;
    type->removeInstance(); CHECK(type->getInstanceCount() == -1); type->addInstance();
    RuntimeObject* object = nullptr;
    CHECK(createRuntimeObject(object, type));
    CHECK(object && object->getObjectSize() == sizeof(T) && type->getInstanceCount() == 1);
    CHECK(destroyRuntimeObject(object) && !object && type->getInstanceCount() == 0);
}
struct Surface : System
{
    Surface() : System(100, 100) {}
    std::string loaded;
    std::vector<TextureHandle> drawn;
    std::function<void()> loading;
    std::vector<std::string>* order = nullptr;
    TextureHandle loadTexture(const char* name, bool menu) override
    { CHECK(menu); loaded = name; if (order) order->push_back("load"); if (loading) loading(); return 71; }
    bool drawTexture(TextureHandle texture, Quad*) override { drawn.push_back(texture); return true; }
    void point(float x, float y) { m_pointerX = x; m_pointerY = y; }
};
struct Sample : Data
{
    float value = 0;
    int reads = 0;
    std::vector<float> writes;
    std::function<void()> reading, writing;
    float getFloat(System*) override { ++reads; if (reading) reading(); return value; }
    bool setFloat(System*, float v) override { writes.push_back(v); value = v; if (writing) writing(); return false; }
};
struct Fragment : Data
{
    std::string value, tag;
    std::vector<std::string>* order = nullptr;
    std::function<void()> reading;
    int getCharacter(System*, int index) override
    {
        if (index == 0) { if (order) order->push_back(tag); if (reading) reading(); }
        return index < int(value.size()) ? static_cast<unsigned char>(value[index]) : 0;
    }
};
struct Picture : VariablePictureNode
{ void bind(Data* a, Data* b, Data* c) { m_first = a; m_middle = b; m_last = c; } TextureHandle texture() { return m_texture; } };
struct Button : BfButtonNode
{
    void bind(Action* action) { m_action = action; m_picture = 11; m_overPicture = 13; }
    TextureHandle current() { return m_currentPicture; }
};
struct Navigation : BfNavigationButtonNode
{
    void bind(Data* over, Data* clicked, Data* active, Action* action, bool mode = false)
    { m_overIndex = over; m_clickedIndex = clicked; m_overActive = active; m_action = action; m_index = 7; m_overButton = mode;
      m_picture = 11; m_overPicture = 13; m_clickedPicture = 17; }
    int status() { return m_status; } bool inside() { return m_inside; } bool wasOver() { return m_wasOver; }
    TextureHandle current() { return m_currentPicture; }
    void clicked(Data* value) { m_clickedIndex = value; }
};
struct Select : BfSelectButtonNode
{
    void bind(Data* clicked, Action* action)
    { m_clickedIndex = clicked; m_action = action; m_index = 7; m_picture = 11; m_overPicture = 13; m_clickedPicture = 17; }
    TextureHandle current() { return m_currentPicture; }
    void clicked(Data* value) { m_clickedIndex = value; }
};
struct Slider : BfSliderNode
{
    void bind(Data* data, float minimum, float maximum, float count)
    { m_data = data; m_minimum = minimum; m_maximum = maximum; m_thumbSpan = count; }
    float offset() { return m_thumbOffset; } float timer() { return m_releaseTimer; }
    void minimum(float value) { m_minimum = value; }
    float target() { return m_state.target; }
};
struct Sized : BfTransformNodeSize
{
    void bind(Data* x, Data* y, Data* width, Data* height)
    { m_xData = x; m_yData = y; m_widthData = width; m_heightData = height; }
    float x() { return m_transformedPosition.x; } float width() { return m_transformedSize.x; }
};
struct Locale : LocaleStringData
{
    bool valid() { return m_cacheValid; }
    void cached(std::wstring text) { m_cachedText = text; m_cacheValid = true; }
};
struct RefusingLocale : LocaleStringData
{
    float input = 0;
    bool setFloat(System*, float value) override { input = value; return false; }
};
// [TEMP] Supplies only the missing-mouse condition of the release timer.
struct MissingMouse : dice::hfe::io::IInputDeviceManager
{
    mutable int queries = 0;
    void addRef() override { unrelated(); }
    int getRef() override { unrelated(); }
    int release() override { unrelated(); }
    void* queryInterface(unsigned int) const override { unrelated(); }
    bool initDevices(unsigned int*) override { unrelated(); }
    dice::hfe::io::IInputDevice* getInputDevice(dice::hfe::io::InputDeviceFlags flags) const override
    { CHECK(flags == dice::hfe::io::IDFMouse); ++queries; return nullptr; }
    unsigned int getInputDevices() const override { unrelated(); }
    bool activateDevices(unsigned int) override { unrelated(); }
    bool deActivateDevices(unsigned int) override { unrelated(); }
    void update(float) override { unrelated(); }
    unsigned int getActiveInputDevices() const override { unrelated(); }
    void* getAllDevices() override { unrelated(); }
};
struct ActionSink : Action
{
    int calls = 0;
    NodeInputEvent event{};
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent* input) override
    { ++calls; event = *input; return false; }
};
struct Properties : Stream
{
    std::vector<std::string> labels;
    int stop = -1;
    bool accept(const char* name) { labels.push_back(name); return int(labels.size()) != stop; }
    bool streamNode0x88(System*, Node*&, const char* name, TypeDescriptor*) override { return accept(name); }
    bool streamNode0x84(System*, Node*&, const char* name, TypeDescriptor*) override { return accept(name); }
    bool streamData(System*, Data*&, const char* name, TypeDescriptor*) override { return accept(name); }
    bool streamAction(System*, Action*&, const char* name, TypeDescriptor*) override { return accept(name); }
    bool streamTexture(System*, TextureHandle*, const char* name) override { return accept(name); }
    bool streamFloat(float*, const char* name) override { return accept(name); }
    bool streamInt(int*, const char* name) override { return accept(name); }
    bool streamBool(bool*, const char* name) override { return accept(name); }
};
struct Visitor : NodeVisitor
{
    Visitor() : NodeVisitor(0) {}
    std::vector<Node*> nodes;
    std::vector<Rect> bounds;
    void traverse0x08(System*, Node*& node, const Rect* rect, NodeState*) override { nodes.push_back(node); bounds.push_back(*rect); }
    void visit(System*, Node*& node, const Rect* rect, NodeState*) override { nodes.push_back(node); bounds.push_back(*rect); }
};
struct NodeSink : Node
{
    int paints = 0, updates = 0;
    bool answer = true;
    Rect bounds{};
    RenderContext context{};
    void paint(System*, const NodeState*, const Rect* rect, const Rect*, RenderContext* c) override
    { ++paints; bounds = *rect; context = *c; }
    bool update(System*, const NodeState*, const Rect*, float) override { ++updates; return answer; }
};
void pictures()
{
    Surface system; Picture picture; Fragment a, b, c, replacement;
    std::vector<std::string> order; system.order = &order;
    a.value = "a/"; a.tag = "a"; a.order = &order;
    b.value = "b"; b.tag = "b"; b.order = &order;
    c.value = ".tga"; c.tag = "c"; c.order = &order;
    picture.bind(&a, &b, &c);
    Rect bounds{0, 0, 100, 20, 0}; NodeState state{1, 1};
    CHECK(picture.updateSelf(&system, &state, &bounds, 1));
    CHECK(system.loaded == "a/b.tga" && picture.texture() == 71);
    CHECK(order == std::vector<std::string>({"a", "b", "c", "load"}));
    replacement.value = "new";
    a.reading = [&] { picture.bind(&a, &replacement, nullptr); };
    CHECK(picture.updateSelf(&system, &state, &bounds, 0)); CHECK(system.loaded == "a/new");
    a.reading = {}; a.value.assign(400, 'x'); picture.bind(&a, nullptr, nullptr);
    CHECK(picture.updateSelf(&system, &state, &bounds, 0)); CHECK(system.loaded.size() == 255);
    for (int stop = 1; stop <= 4; ++stop) {
        Properties properties; properties.stop = stop;
        CHECK(!picture.streamProperties(&system, &properties)); CHECK(int(properties.labels.size()) == stop);
    }
    Properties properties; CHECK(picture.streamProperties(&system, &properties));
    CHECK(properties.labels == std::vector<std::string>({"Next node", "First part", "Middle part", "Last part"}));
    slot(&VariablePictureNode::updateSelf, 0x64); slot(&VariablePictureNode::paintSelf, 0x68);
    slot(&Bf2SinMoveEffect::drawCharacter, 0x4c); slot(&Bf2SinMoveEffect::drawTexture, 0x50);
}
void buttons()
{
    Surface system; ActionSink action; Button button; button.bind(&action);
    NodeState state{1, 1}; Rect bounds{10, 20, 100, 100, 0};
    RenderContext context{};
    system.point(11, 21);
    CHECK(button.updateSelf(&system, &state, &bounds, 0) && button.current() == 13);
    CHECK(button.onEvent1(&system, &bounds, &state, 1, 9, 2) && action.calls == 1);
    CHECK(action.event.type == 1 && action.event.index == 0 && action.event.first == 0 && action.event.field10 == 0);
    button.paintSelf(&system, &state, &bounds, nullptr, &context); CHECK(system.drawn.back() == 13);
    for (auto point : std::vector<std::pair<float,float>>{{10,21},{30,21},{11,20},{11,40},
         {std::numeric_limits<float>::quiet_NaN(),21}}) {
        system.point(point.first, point.second);
        CHECK(button.updateSelf(&system, &state, &bounds, 0) && button.current() == 11);
        CHECK(button.onEvent1(&system, &bounds, &state, 1, 0, 0) && action.calls == 1);
    }
    Sample over, clicked, active; Navigation navigation;
    navigation.bind(&over, &clicked, &active, &action); system.point(11,21);
    CHECK(navigation.updateSelf(&system, &state, &bounds, 0));
    CHECK(navigation.inside() && navigation.wasOver() && navigation.status() == 0 && active.value == 1 && over.value == 7);
    CHECK(navigation.onEvent1(&system, &bounds, &state, 1,0,0) && clicked.value == 7 && action.calls == 2);
    CHECK(navigation.onEvent1(&system, &bounds, &state, 1,0,0) && action.calls == 2);
    CHECK(navigation.updateSelf(&system, &state, &bounds, 0) && navigation.current() == 17 && navigation.status() == 3);
    system.point(10,20); CHECK(navigation.updateSelf(&system, &state, &bounds, 0));
    CHECK(!navigation.inside() && active.value == 0 && over.value == 0);
    navigation.paintSelf(&system, &state, &bounds, nullptr, &context); CHECK(system.drawn.back() == 17);
    clicked.value = 0;
    clicked.reading = [&] { navigation.clicked(nullptr); };
    CHECK(navigation.onEvent1(&system, &bounds, &state, 2,0,0) == false);
    Select select; select.bind(&clicked, &action); system.point(11,21); clicked.reading = {};
    clicked.value = 7.9f;
    CHECK(select.updateSelf(&system, &state, &bounds, 0) && select.current() == 17);
    CHECK(select.onEvent1(&system, &bounds, &state, 1,0,0) && action.calls == 2);
    // Equality followed by a callback clearing the data still executes the action.
    clicked.reading = [&] { select.clicked(nullptr); };
    CHECK(select.onEvent1(&system, &bounds, &state, 1,0,0) && action.calls == 3);
    Properties properties; CHECK(navigation.streamProperties(&system, &properties));
    CHECK(properties.labels == std::vector<std::string>({"Next node","Picture","Mouse over picture","Clicked picture","Action",
         "MouseOver button","Index","Current mouseover index","Current clicked index","MouseOver active","Width","Height"}));
    for (int stop = 1; stop <= 12; ++stop) { Properties p; p.stop=stop; CHECK(!navigation.streamProperties(&system,&p)); CHECK(int(p.labels.size())==stop); }
    slot(&BfButtonNode::streamProperties,0x30); slot(&BfNavigationButtonNode::updateSelf,0x64);
    slot(&BfSelectButtonNode::onEvent1,0x74); slot(&BfSelectButtonNode::paintSelf,0x68);
}
void sliders()
{
    Surface system; Slider slider; Sample data; NodeSink thumb, next;
    NodeState state{1,1}; Rect bounds{10,20,100,20,0}; RenderContext context{};
    slider.bind(&data,0,10,2); data.value=5;
    slider.syncFromData(&system,&bounds.width); CHECK(slider.offset()==40);
    slider.setChild(1,&thumb); slider.setChild(0,&next); slider.setChild(8,nullptr);
    CHECK(slider.getChild(1)==&thumb && slider.getChild(-1)==&next && slider.getChild(8)==&next);
    Visitor visitor; slider.visitChildren(&system,&state,&bounds,&visitor);
    CHECK(visitor.nodes==std::vector<Node*>({&thumb,&next})); CHECK(visitor.bounds[0].x==50 && visitor.bounds[0].width==20);
    slider.paint(&system,&state,&bounds,nullptr,&context); CHECK(thumb.paints==1 && next.paints==1 && thumb.bounds.x==50);
    thumb.answer=false; CHECK(!slider.update(&system,&state,&bounds,0)); CHECK(thumb.updates==1 && next.updates==0);
    thumb.answer=true;
    data.value=20; CHECK(slider.updateSelf(&system,&state,&bounds,0)); CHECK(data.value==10);
    data.value=std::numeric_limits<float>::quiet_NaN(); CHECK(slider.updateSelf(&system,&state,&bounds,0)); CHECK(std::isnan(data.value));
    // Capture the scale before the getter; reload the minimum after it returns.
    data.value=5; data.reading=[&]{slider.minimum(1);};
    slider.bind(&data,0,10,2); slider.syncFromData(&system,&bounds.width); CHECK(slider.offset()==32); data.reading={};
    slider.bind(&data,0,10,2); data.value=5; slider.syncFromData(&system,&bounds.width);
    system.point(55,21); CHECK(slider.onEvent1(&system,&bounds,&state,1,0,1)); CHECK(system.getLockCount()==1);
    MissingMouse mouse; dice::hfe::io::inputDeviceManager = &mouse;
    NodeState held{1,-2};
    CHECK(slider.updateSelf(&system,&held,&bounds,0.25f) && slider.timer()==0.25f && mouse.queries==0);
    CHECK(slider.updateSelf(&system,&held,&bounds,0.01f) && slider.timer()==0 && mouse.queries==1 && system.getLockCount()==1);
    CHECK(!slider.onEvent3(&system,&bounds,&state,1,0) && system.getLockCount()==0);
    dice::hfe::io::inputDeviceManager = nullptr;
    // The far-edge sum remains extended until comparison, rather than rounded to double.
    Slider large; large.bind(&data,0,10,10); large.setChild(1,&thumb);
    Rect largeBounds{-1,0,std::ldexp(1.0f,60),20,0}; NodeState hovering{-2,1};
    system.point(largeBounds.width,1);
    CHECK(large.update(&system,&hovering,&largeBounds,0));
#if defined(BF2X87_CLIENT_FLOAT)
    CHECK(large.target()<0); // The native client policy rounds the sum to binary32.
#else
    CHECK(large.target()==1);
#endif
    Bf2SliderNode named; CHECK(named.getName()==nullptr); CHECK(named.setName("slider") && std::strcmp(named.getName(),"slider")==0);
    CHECK(named.setName(nullptr) && named.getName()==nullptr && named.setDataForHud(&data));
    Properties properties; CHECK(slider.streamProperties(&system,&properties));
    CHECK(properties.labels==std::vector<std::string>({"Next node","Cursor node","Data","Minimum value","Maximum value","Number visible"}));
    for(int stop=1;stop<=6;++stop){Properties p;p.stop=stop;CHECK(!slider.streamProperties(&system,&p));CHECK(int(p.labels.size())==stop);}
    slot(&BfSliderNode::getChild,0x44); slot(&BfSliderNode::setChild,0x4c); slot(&BfSliderNode::visitChildren,0x50);
    slot(&BfSliderNode::paint,0x54); slot(&BfSliderNode::update,0x58); slot(&BfSliderNode::onEvent3,0x7c);
}
void sized()
{
    Sized node; Sample x,y,width,height; Properties properties;
    x.value=3; y.value=4; width.value=50; height.value=60; node.bind(&x,&y,&width,&height);
    CHECK(node.streamProperties(nullptr,&properties) && node.x()==3 && node.width()==50);
    CHECK(properties.labels==std::vector<std::string>({"Next node","X","Y","Width","Height","Transformed node"}));
    for(int stop=1;stop<=6;++stop){Properties p;p.stop=stop;CHECK(!node.streamProperties(nullptr,&p));CHECK(int(p.labels.size())==stop);}
    slot(&BfTransformNodeSize::streamProperties,0x30); slot(&BfTransformNodeSize::paint,0x54);
}
void locale()
{
    Locale value;
    CHECK(value.getFloat(nullptr)==0 && !value.valid());
    CHECK(value.setFloat(nullptr,1.5f) && value.getFloat(nullptr)==2);
    CHECK(value.setFloat(nullptr,-1.5f) && value.getFloat(nullptr)==-1);
    CHECK(value.setString(nullptr,"12.9") && value.getFloat(nullptr)==13);
    CHECK(value.setString(nullptr,nullptr) && value.getFloat(nullptr)==0);
    CHECK(value.setFloat(nullptr,std::numeric_limits<float>::quiet_NaN()));
    CHECK(value.getFloat(nullptr)==static_cast<float>(std::numeric_limits<int>::min()));
    // [TEMP] Model only an already-filled cache; no lookup collaborator is supplied.
    value.cached(L"cache"); CHECK(value.getCharacter(nullptr,0)=='c' && value.getCharacter(nullptr,5)==0);
    value.invalidate(); CHECK(!value.valid());
    RefusingLocale refusalValue; CHECK(refusalValue.setString(nullptr,"4.25") && refusalValue.input==4.25f);
    value.cached(L"kept");
    Properties properties; CHECK(value.streamProperties(nullptr,&properties));
    CHECK(value.valid());
    CHECK(properties.labels==std::vector<std::string>({"Int"}));
    Properties refusal; refusal.stop=1; CHECK(!value.streamProperties(nullptr,&refusal));
    slot(&LocaleStringData::setFloat,0x4c); slot(&LocaleStringData::getCharacter,0x64);
    slot(&LocaleStringData::invalidate,0x70);
}
}
int main()
{
    CHECK(TypeDescriptor::find("LocaleStringData") == LocaleStringData::getClassType());
    CHECK(TypeDescriptor::find("dice::meme::LocaleStringData") == LocaleStringData::getClassType());
    descriptor<VariablePictureNode,Node>("VariablePictureNode");
    descriptor<Bf2SinMoveEffect,SinMoveEffect>("Bf2SinMoveEffect");
    descriptor<BfTransformNodeSize,TransformNode>("BfTransformNodeSize");
    descriptor<BfSliderNode,SliderNode>("BfSliderNode"); descriptor<Bf2SliderNode,BfSliderNode>("Bf2SliderNode");
    descriptor<BfButtonNode,Node>("BfButtonNode"); descriptor<BfNavigationButtonNode,BfButtonNode>("BfNavigationButtonNode");
    descriptor<BfSelectButtonNode,BfButtonNode>("BfSelectButtonNode");
    // Explicit descriptor access still permits isolated checks of recovered bodies.
    descriptor<LocaleStringData,StringData>("LocaleStringData");
    descriptor<VariableEffectNode,EffectNode>("VariableEffectNode"); descriptor<TransitionalEffectNode,EffectNode>("TransitionalEffectNode");
    descriptor<TransitionalShowEffectNode,EffectNode>("TransitionalShowEffectNode"); descriptor<TransitionalHideEffectNode,EffectNode>("TransitionalHideEffectNode");
    descriptor<NormalToFocusEffectNode,EffectNode>("NormalToFocusEffectNode"); descriptor<FocusEffectNode,EffectNode>("FocusEffectNode");
    descriptor<NotFocusEffectNode,EffectNode>("NotFocusEffectNode"); descriptor<ExtendedNormalToFocusEffectNode,NormalToFocusEffectNode>("ExtendedNormalToFocusEffectNode");
    descriptor<FocusToPressedEffectNode,EffectNode>("FocusToPressedEffectNode"); descriptor<ExtendedFocusToPressedEffectNode,FocusToPressedEffectNode>("ExtendedFocusToPressedEffectNode");
    BfSliderNode::getClassType()->addInstance();
    CHECK(Bf2SliderNode::getClassType()->getInstanceCount()==0 && BfButtonNode::getClassType()->getInstanceCount()==0);
    BfSliderNode::getClassType()->removeInstance();
    slot(&TypeDescriptor::create,0x08); slot(&TypeDescriptor::addInstance,0x10); slot(&TypeDescriptor::removeInstance,0x14);
    slot(&TypeDescriptor::getInstanceCount,0x18); slot(&TypeDescriptor::getInstanceSize,0x1c);
    pictures(); buttons(); sliders(); sized(); locale();
    std::printf("BFMeme menu: %d checks, %d failures\n",checks,failures);
    return failures ? 1 : 0;
}
#endif
