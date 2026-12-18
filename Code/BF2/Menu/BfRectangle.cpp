#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Individual source placement [INFERRED] beside the client menu node family.
#include "BfRectangle.h"
#if !DEDICATED
#include "../External/BFMeme/Effect.h"
#include "../External/BFMeme/Quad.h"
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include "../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x007C9490: factory initializes the thickness to one.
BfRectangle::BfRectangle() : m_thickness(1.0f) {}
// BF2.exe 0x007C94C0
TypeDescriptor* BfRectangle::getClassType()
{
    // Descriptor 0x00936D8C; BF2.exe 0x007C9490 create;
    // BF2.exe 0x007C9020 addInstance; BF2.exe 0x007C9030 removeInstance;
    // BF2.exe 0x007C9040 getInstanceCount; size 0x00834800.
    static ClassTypeDescriptor<BfRectangle, Node> type("dice::meme::BfRectangle");
    return &type;
}
// BF2.exe 0x007C94C0
TypeDescriptor* BfRectangle::getType() { return getClassType(); }
// BF2.exe 0x00834800
unsigned int BfRectangle::getObjectSize() { return sizeof(BfRectangle); }
namespace {
// BF2.exe 0x0086B590
TypeDescriptor* const registeredBfRectangleType = BfRectangle::getClassType();
// Source-level spelling of the repeated position stores in 0x007C9050.
void positions(Quad& quad, float x0, float y0, float x1, float y1,
               float x2, float y2, float x3, float y3)
{
    quad.corners[0].x = x0; quad.corners[0].y = y0; quad.corners[0].z = 0;
    quad.corners[1].x = x1; quad.corners[1].y = y1; quad.corners[1].z = 0;
    quad.corners[2].x = x2; quad.corners[2].y = y2; quad.corners[2].z = 0;
    quad.corners[3].x = x3; quad.corners[3].y = y3; quad.corners[3].z = 0;
}
}
// BF2.exe 0x007C8FE0
bool BfRectangle::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    return stream->streamFloat(&m_thickness, "Thickness") != false;
}
// BF2.exe 0x007C9050: state, clip and thickness are unused; every draw result is discarded.
void paintBorderRectangle(System* system, const NodeState*, const Rect* bounds,
                          const Rect*, RenderContext* context, float)
{
    using namespace bf2x87;
    const float left = bounds->x;
    const float top = bounds->y;
    const float width = bounds->width;
    const float height = bounds->height;
    const float alpha = context->field0c;
    Quad shade;
    const float shadeAlpha = store(mul(wide(alpha), wide(0.4f)));
    for (int i = 0; i != 4; ++i) shade.corners[i].color = {0, 0, 0, shadeAlpha};
    const float right = store(add(wide(width), wide(left)));
    const float bottom = store(add(wide(height), wide(top)));
    positions(shade, left, top, right, top, right, bottom, left, bottom);
    drawContextTexture(context, system, 0, &shade);
    // The second shaded quad is degenerate in the original too.
    positions(shade, left, bottom, right, bottom, right, bottom, left, bottom);
    drawContextTexture(context, system, 0, &shade);
    Quad border;
    const float innerTop = store(add(wide(top), wide(2.0f)));
    for (int i = 0; i != 4; ++i) border.corners[i].color.a = alpha;
    positions(border, left, top, right, top, right, innerTop, left, innerTop);
    drawContextTexture(context, system, 0, &border);
    const float innerRight = store(sub(wide(right), wide(2.0f)));
    positions(border, innerRight, innerTop, right, innerTop, right, bottom, innerRight, bottom);
    drawContextTexture(context, system, 0, &border);
    const float innerBottom = store(sub(wide(bottom), wide(2.0f)));
    positions(border, left, innerBottom, innerRight, innerBottom, innerRight, bottom, left, bottom);
    drawContextTexture(context, system, 0, &border);
    const float innerLeft = store(add(wide(left), wide(2.0f)));
    positions(border, left, innerTop, innerLeft, innerTop, innerLeft, bottom, left, bottom);
    drawContextTexture(context, system, 0, &border);
    positions(border, left, bottom, innerLeft, bottom, left, innerBottom, left, bottom);
    drawContextTexture(context, system, 0, &border);
}
// BF2.exe 0x007C9460
void BfRectangle::paintSelf(System* system, const NodeState* state, const Rect* bounds,
                             const Rect* clip, RenderContext* context)
{
    paintBorderRectangle(system, state, bounds, clip, context, m_thickness);
}
#if defined(_M_IX86)
static_assert(sizeof(BfRectangle) == 12, "client BfRectangle storage");
#endif
} }
#endif
