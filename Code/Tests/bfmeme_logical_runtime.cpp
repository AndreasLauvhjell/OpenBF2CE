// [TEMP] [CHOSEN, not recovered] Match the fixture's supported image and platform.
#if !DEDICATED && !defined(_WIN32)
// [TEMP] Content-free fixtures for BF2.exe 0x0082E700..0x0082EFC0.
#include "../BF2/External/BFMeme/NotEqualData.h"
#include "../BF2/External/BFMeme/LessEqualData.h"
#include "../BF2/External/BFMeme/LessData.h"
#include "../BF2/External/BFMeme/ExclusiveOrData.h"
#include "../BF2/External/BFMeme/TypeDescriptor.h"
#include "../BF2/External/BFMeme/RotateAroundCoordinateEffect.h"
#include "../BF2/External/BFMeme/StateEffectNodes.h"
#include "../BF2/External/BFMeme/RightAlignedStyle.h"
#include "../BF2/External/BFMeme/CenterAlignedStyle.h"
#include "../BF2/External/BFMeme/ActionFunction.h"
#include "../BF2/External/BFMeme/ZoomNode.h"
#include "../BF2/External/BFMeme/DisableNode.h"
#include "../BF2/External/BFMeme/EditNode.h"
#include "../BF2/External/BFMeme/IfElseEventActionNode.h"
#include "../BF2/External/BFMeme/NativeSavedDispatch.h"
#include "../BF2/External/BFMeme/Quad.h"
#include "../BF2/External/BFMeme/BoolData.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>
using namespace dice::meme;

// [TEMP] The fixture never calls the formatting-warning collaborator.
namespace dice { namespace meme {
void systemPrintf(System*, const char*, ...)
{
    std::fputs("unexpected BFMeme formatting warning\n", stderr);
    std::abort();
}
} }
namespace {
int checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
struct Sample : Data
{
    float value = 0;
    int id = 0;
    std::vector<int>* calls = nullptr;
    LogicalData* owner = nullptr;
    Data* replacement = nullptr;
    int count = 0;
    float getFloat(System*) override
    {
        ++count;
        if (calls) calls->push_back(id);
        if (owner) owner->setData(this, replacement);
        return value;
    }
};
struct Rotation : RotateEffect
{
    void bind(Data* start, Data* multiplier) { m_startAngle = start; m_angleMultiplier = multiplier; }
};
struct CoordinateRotation : RotateAroundCoordinateEffect
{
    void bind(Data* start, Data* multiplier, Data* x, Data* y)
    { m_startAngle = start; m_angleMultiplier = multiplier; m_x = x; m_y = y; }
};
struct DrawSink : Effect
{
    Quad* quad = nullptr;
    RenderContext* context = nullptr;
    int character = 0, index = 0;
    FontHandle font = 0;
    TextureHandle texture = 0;
    bool drawCharacter(System*, int c, FontHandle f, int i, Quad* q, RenderContext* r) override
    { character = c; font = f; index = i; quad = q; context = r; return false; }
    bool drawTexture(System*, TextureHandle t, Quad* q, RenderContext* r) override
    { texture = t; quad = q; context = r; return false; }
};
template<class Member> void slot(Member member, unsigned int peOffset)
{
    // Native Itanium has a second destructor entry before all remaining slots.
    CHECK(native_dispatch::VirtualMember::decode(member).slot() == peOffset / 4 + 1);
}
void virtualOrder()
{
    slot(&NotEqualData::getFloat, 0x5c);
    slot(&LessEqualData::getFloat, 0x5c);
    slot(&LessData::getFloat, 0x5c);
    slot(&ExclusiveOrData::getFloat, 0x5c);
    slot(&RightAlignedStyle::drawText, 0x4c);
    slot(&CenterAlignedStyle::drawText, 0x4c);
    slot(&ActionFunction::call, 0x40);
    slot(&ZoomNode::visitChildren, 0x50); slot(&ZoomNode::paint, 0x54); slot(&ZoomNode::update, 0x58);
    slot(&DisableNode::visit0x34, 0x34); slot(&DisableNode::getState, 0x60);
    slot(&DisableNode::visitChildren, 0x50); slot(&DisableNode::paint, 0x54); slot(&DisableNode::update, 0x58);
    slot(&RotateEffect::drawCharacter, 0x4c); slot(&RotateEffect::drawTexture, 0x50);
    slot(&RotateAroundCoordinateEffect::drawCharacter, 0x4c); slot(&RotateAroundCoordinateEffect::drawTexture, 0x50);
    slot(&EditNode::updateSelf, 0x64); slot(&EditNode::paintSelf, 0x68);
    slot(&EditNode::onEvent1, 0x74); slot(&EditNode::onEvent4, 0x80);
    slot(&IfElseEventActionNode::streamProperties, 0x30); slot(&IfElseEventActionNode::dispatchEvent, 0x6c);
    slot(&VariableEffectNode::paint, 0x54); slot(&TransitionalEffectNode::paint, 0x54);
    slot(&TransitionalShowEffectNode::paint, 0x54); slot(&TransitionalHideEffectNode::paint, 0x54);
    slot(&NormalToFocusEffectNode::paint, 0x54); slot(&FocusEffectNode::paint, 0x54);
    slot(&NotFocusEffectNode::paint, 0x54); slot(&ExtendedNormalToFocusEffectNode::paint, 0x54);
    slot(&FocusToPressedEffectNode::paint, 0x54); slot(&ExtendedFocusToPressedEffectNode::paint, 0x54);
}
void rotations()
{
    Sample start, multiplier, x, y;
    std::vector<int> calls;
    start.id = 1; multiplier.id = 2; x.id = 3; y.id = 4;
    start.calls = multiplier.calls = x.calls = y.calls = &calls;
    start.value = 1.5707963267948966f;
    multiplier.value = 0;
    Rotation rotation;
    CoordinateRotation coordinate;
    rotation.bind(&start, &multiplier);
    coordinate.bind(&start, &multiplier, &x, &y);
    DrawSink sink;
    RenderContext parent{nullptr, &sink, 0, 0, 0, 0, 0};
    RenderContext context{&parent, &rotation, 0, 0, 0, 0, 1};
    const Rect bounds{0, 0, 2, 2, 7};
    Quad quad(&bounds, nullptr);
    CHECK(!rotation.drawTexture(nullptr, 17, &quad, &context));
    CHECK(calls == std::vector<int>({1, 2}));
    CHECK(sink.quad == &quad && sink.context == &parent && sink.texture == 17);
    // BF2.exe 0x00800BE0 rotates clockwise: x'=dx*cos+dy*sin, y'=dy*cos-dx*sin.
    CHECK(std::fabs(quad.corners[0].x) < 0.00001f && std::fabs(quad.corners[0].y - 2) < 0.00001f);
    CHECK(std::fabs(quad.corners[2].x - 2) < 0.00001f && std::fabs(quad.corners[2].y) < 0.00001f);
    CHECK(quad.corners[0].z == 7);
    Quad glyph(&bounds, nullptr); calls.clear(); context.effect = &coordinate;
    CHECK(!coordinate.drawCharacter(nullptr, 65, 19, 23, &glyph, &context));
    CHECK(calls == std::vector<int>({1, 2, 3, 4}));
    CHECK(sink.quad == &glyph && sink.context == &parent && sink.character == 65 && sink.font == 19 && sink.index == 23);
    CHECK(std::fabs(glyph.corners[0].x) < 0.00001f && std::fabs(glyph.corners[0].y) < 0.00001f);
    CHECK(std::fabs(glyph.corners[2].x - 2) < 0.00001f && std::fabs(glyph.corners[2].y + 2) < 0.00001f);
    TypeDescriptor* first = RotateEffect::getClassType();
    TypeDescriptor* second = RotateAroundCoordinateEffect::getClassType();
    CHECK(first->getBaseType() == Effect::getClassType());
    CHECK(second->getBaseType() == first);
    CHECK(first->getInstanceSize() == sizeof(RotateEffect));
    CHECK(second->getInstanceSize() == sizeof(RotateAroundCoordinateEffect));
    first->addInstance(); CHECK(first->getInstanceCount() == 1 && second->getInstanceCount() == 0);
    first->removeInstance(); second->removeInstance(); CHECK(second->getInstanceCount() == -1);
    second->addInstance();
}
template<class T> void lifecycle(const char* name)
{
    TypeDescriptor* type = T::getClassType();
    CHECK(TypeDescriptor::find(name) == type);
    CHECK(type->getBaseType() == LogicalData::getClassType());
    CHECK(type->getInstanceSize() == sizeof(T));
    CHECK(type->getInstanceCount() == 0);
    type->removeInstance();
    CHECK(type->getInstanceCount() == -1);
    type->addInstance();
    RuntimeObject* object = nullptr;
    CHECK(createRuntimeObject(object, type));
    CHECK(object && object->getType() == type);
    CHECK(type->getInstanceCount() == 1);
    CHECK(object->getObjectSize() == sizeof(T));
    CHECK(static_cast<T*>(object)->getFloat(nullptr) == 0.0f);
    CHECK(destroyRuntimeObject(object));
    CHECK(!object && type->getInstanceCount() == 0);
}
}
int main()
{
    // BF2.exe 0x0082DD30, 0x0082E600 and 0x0082E660: lowercase ASCII and unsigned bounds.
    LogicalData spelling;
    const char* words[] = {"false", "true"};
    for (int value = 0; value != 2; ++value)
        for (int index = -1; index != 7; ++index)
        {
            const int expected = index < 0 || index >= (value ? 4 : 5) ? 0 : words[value][index];
            CHECK(booleanCharacter(value != 0, index) == expected);
            CHECK((value ? spelling.trueCharacter(index) : spelling.falseCharacter(index)) == expected);
        }
    // BF2.exe 0x0082EDC0: samples on every request, including invalid indices; unordered selects true.
    struct LogicalSample : LogicalData {
        int calls = 0;
        float value = 0;
        float getFloat(System*) override { ++calls; return value; }
    } sample;
    CHECK(sample.getCharacter(nullptr, 0) == 'f' && sample.calls == 1);
    sample.value = std::numeric_limits<float>::quiet_NaN();
    CHECK(sample.getCharacter(nullptr, 0) == 't' && sample.calls == 2);
    CHECK(sample.getCharacter(nullptr, -1) == 0 && sample.calls == 3);
    CHECK(sample.getCharacter(nullptr, 4) == 0 && sample.calls == 4);

    virtualOrder();
    rotations();
    lifecycle<NotEqualData>("NotEqualData");
    lifecycle<LessEqualData>("LessEqualData");
    lifecycle<LessData>("LessData");
    lifecycle<ExclusiveOrData>("ExclusiveOrData");
    Sample first, second, replacement;
    std::vector<int> calls;
    first.id = 1; second.id = 2; replacement.id = 3;
    first.calls = second.calls = replacement.calls = &calls;
    NotEqualData unequal;
    LessEqualData lessEqual;
    LessData less;
    ExclusiveOrData exclusive;
    LogicalData* nodes[] = {&unequal, &lessEqual, &less, &exclusive};
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const float values[] = {0.0f, -0.0f, -2.0f, 3.0f, inf, -inf, nan};
    for (float a : values) for (float b : values)
    {
        first.value = a; second.value = b;
        const bool expected[] = {a != b, b >= a, b > a, (a != 0) != (b != 0)};
        for (int i = 0; i != 4; ++i)
        {
            nodes[i]->setData(&first, &second);
            calls.clear();
            CHECK(nodes[i]->getFloat(nullptr) == (expected[i] ? 1.0f : 0.0f));
            CHECK(calls == std::vector<int>({1, 2}));
        }
    }
    for (LogicalData* node : nodes)
    {
        node->setData(&first, nullptr); calls.clear();
        CHECK(node->getFloat(nullptr) == 0.0f && calls.empty());
        node->setData(nullptr, &second);
        CHECK(node->getFloat(nullptr) == 0.0f && calls.empty());
    }
    // Comparisons retain the second receiver; XOR reloads it after the first callback.
    first.value = 0; second.value = 0; replacement.value = 1;
    first.replacement = &replacement;
    for (int i = 0; i != 4; ++i)
    {
        first.owner = nodes[i]; nodes[i]->setData(&first, &second); calls.clear();
        const float result = nodes[i]->getFloat(nullptr);
        CHECK(calls == std::vector<int>({1, i == 3 ? 3 : 2}));
        CHECK(result == (i == 1 || i == 3 ? 1.0f : 0.0f));
    }
    first.owner = nullptr;
    // Direct construction does not adjust the descriptor count; runtime helpers do.
    NotEqualData::getClassType()->addInstance();
    CHECK(NotEqualData::getClassType()->getInstanceCount() == 1);
    CHECK(LessEqualData::getClassType()->getInstanceCount() == 0);
    CHECK(LessData::getClassType()->getInstanceCount() == 0);
    CHECK(ExclusiveOrData::getClassType()->getInstanceCount() == 0);
    NotEqualData::getClassType()->removeInstance();
    std::printf("BFMeme logical data: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
#endif
