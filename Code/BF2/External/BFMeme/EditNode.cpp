#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme node family.
#include "EditNode.h"
#if !DEDICATED
#include "Data.h"
#include "Effect.h"
#include "Quad.h"
#include "Stream.h"
#include "System.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
#include <cstring>
namespace dice { namespace meme {
// BF2.exe 0x008306F0
EditNode::EditNode() : m_string(nullptr), m_font(0), m_maxCharacters(-1),
    m_firstVisible(0), m_cursor(0), m_blinkTime(-0.4f), m_focused(false) {}
// BF2.exe 0x00830230
unsigned int EditNode::getObjectSize() { return sizeof(EditNode); }
// BF2.exe 0x00830740
TypeDescriptor* EditNode::getClassType()
{
    // Table 0x0094BD1C: BF2.exe 0x008306F0 create; BF2.exe 0x00830200 addInstance;
    // BF2.exe 0x00830210 removeInstance; BF2.exe 0x00830220 getInstanceCount;
    // BF2.exe 0x00830230 getInstanceSize.
    static ClassTypeDescriptor<EditNode, Node> type("dice::meme::EditNode");
    return &type;
}
// BF2.exe 0x00830740
TypeDescriptor* EditNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870940
TypeDescriptor* const registeredEditNodeType = EditNode::getClassType();
}
// BF2.exe 0x008300A0
bool EditNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamFont(system, &m_font, "Font")) return false;
    if (!stream->streamData(system, m_string, "String", nullptr)) return false;
    return stream->streamInt(&m_maxCharacters, "Max characters(-1 = no limit)") != false;
}
// BF2.exe 0x00830110
bool EditNode::updateSelf(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    if (!Node::updateSelf(system, state, bounds, delta)) return false;
    const bf2x87::Real time = bf2x87::add(bf2x87::wide(delta), bf2x87::wide(m_blinkTime));
    m_blinkTime = bf2x87::store(time);
    if (time >= bf2x87::wide(0.4f)) m_blinkTime = -0.4f;
    return true;
}
// BF2.exe 0x00830160
void EditNode::updateVisibleStart(System* system, const Rect* bounds)
{
    if (!m_string) return;
    if (m_cursor <= m_firstVisible) { m_firstVisible = m_cursor; return; }
    float remaining = bounds->width;
    for (int index = m_cursor - 1; index >= m_firstVisible; --index)
    {
        GlyphMetrics metrics;
        const FontHandle font = m_font;
        const int character = m_string->getCharacter(system, index);
        system->getGlyphMetrics(character, font, &metrics);
        using namespace bf2x87;
        const Real width = add(add(wide(metrics.rightBearing), wide(metrics.width)), wide(metrics.leftBearing));
        const Real next = sub(wide(remaining), width);
        remaining = store(next);
        if (next <= wide(0.0f)) { m_firstVisible = index + 1; return; }
    }
}
// BF2.exe 0x00830240
void EditNode::paintSelf(System* system, const NodeState*, const Rect* bounds,
                         const Rect*, RenderContext* context)
{
    if (!m_string) return;
    using namespace bf2x87;
    float x = bounds->x;
    float y = bounds->y;
    const float right = store(add(wide(x), wide(bounds->width)));
    const float lineHeight = system->getFontHeight(m_font);
    y = store(add(wide(lineHeight), wide(y)));
    Rect glyphBounds = *bounds;
    int index = m_firstVisible;
    int elementIndex = 0;
    int character = m_string->getCharacter(system, index);
    while (character)
    {
        GlyphMetrics metrics;
        system->getGlyphMetrics(character, m_font, &metrics);
        glyphBounds.y = store(sub(wide(y), wide(metrics.verticalOffset)));
        glyphBounds.width = metrics.width;
        glyphBounds.height = metrics.height;
        glyphBounds.x = x;
        if (x >= right) break; // C0 alone: unordered continues
        Quad glyph(&glyphBounds, bounds);
        if (!drawContextCharacter(context, system, character, m_font, elementIndex, &glyph)) return;
        if (index == m_cursor && m_blinkTime >= 0.0f && m_focused)
        {
            glyphBounds.y = store(sub(wide(y), wide(lineHeight)));
            glyphBounds.width = 2.0f;
            glyphBounds.height = lineHeight;
            Quad cursor(&glyphBounds, nullptr);
            drawContextTexture(context, system, 0, &cursor);
        }
        const int nextIndex = index + 1;
        ++elementIndex;
        x = store(add(add(add(wide(metrics.rightBearing), wide(metrics.width)), wide(metrics.leftBearing)), wide(x)));
        index = nextIndex;
        character = m_string->getCharacter(system, index);
    }
    if (index == m_cursor && m_blinkTime >= 0.0f && m_focused)
    {
        glyphBounds.x = x;
        glyphBounds.y = store(sub(wide(y), wide(lineHeight)));
        glyphBounds.width = 2.0f;
        glyphBounds.height = lineHeight;
        Quad cursor(&glyphBounds, nullptr);
        drawContextTexture(context, system, 0, &cursor);
    }
}
// BF2.exe 0x00830420
bool EditNode::onEvent1(System* system, const Rect* bounds, const NodeState*, int key, int index, int)
{
    if (index != 1) return false;
    if (key == 1)
    {
        if (m_focused)
        {
            m_focused = false;
            system->unlockPointer();
            return false;
        }
        m_focused = true;
        system->lockPointer();
    }
    if (!m_focused || !m_string) return false;
    const int length = m_string->getStringLength(system);
    switch (key)
    {
    case 5:
        if (m_cursor > 0) --m_cursor;
        break;
    case 7:
        if (m_cursor < length) ++m_cursor;
        break;
    case 6:
    case 8:
    {
        char* buffer = static_cast<char*>(::operator new(length + 2));
        m_string->getString(system, buffer, length + 2);
        if (m_cursor == length)
        {
            buffer[length] = key == 6 ? ' ' : '@';
            buffer[length + 1] = 0;
        }
        else buffer[length] = 0;
        if (key == 6)
        {
            buffer[m_cursor] = static_cast<char>(static_cast<unsigned char>(buffer[m_cursor]) - 1u);
            if (static_cast<signed char>(buffer[m_cursor]) < 0x20) buffer[m_cursor] = 'z';
        }
        else
        {
            buffer[m_cursor] = static_cast<char>(static_cast<unsigned char>(buffer[m_cursor]) + 1u);
            if (static_cast<signed char>(buffer[m_cursor]) > 0x7a) buffer[m_cursor] = ' ';
        }
        m_string->setString(system, buffer);
        ::operator delete(buffer);
        break;
    }
    case 14:
        if (m_cursor < length)
        {
            char* buffer = static_cast<char*>(::operator new(length + 1));
            m_string->getString(system, buffer, length + 1);
            std::memmove(buffer + m_cursor, buffer + m_cursor + 1, length - m_cursor);
            m_string->setString(system, buffer);
            ::operator delete(buffer);
        }
        break;
    case 15:
        if (m_cursor > 0)
        {
            char* buffer = static_cast<char*>(::operator new(length + 1));
            m_string->getString(system, buffer, length + 1);
            std::memmove(buffer + m_cursor - 1, buffer + m_cursor, length - m_cursor + 1);
            m_string->setString(system, buffer);
            ::operator delete(buffer);
            --m_cursor;
        }
        break;
    default: break;
    }
    updateVisibleStart(system, bounds);
    return true;
}
// BF2.exe 0x00830650
bool EditNode::onEvent4(System* system, const Rect* bounds, const NodeState*, int character, int, int)
{
    if (!m_focused || !m_string) return false;
    const int length = m_string->getStringLength(system);
    char* buffer = static_cast<char*>(::operator new(length + 2));
    m_string->getString(system, buffer, length + 2);
    std::memmove(buffer + m_cursor + 1, buffer + m_cursor, length - m_cursor + 1);
    buffer[m_cursor] = static_cast<char>(character);
    m_string->setString(system, buffer);
    ::operator delete(buffer);
    ++m_cursor; // unconditional, even if setString refuses the edit
    updateVisibleStart(system, bounds);
    return true;
}
#if defined(_M_IX86)
static_assert(sizeof(EditNode) == 36, "client EditNode storage");
#endif
} }
#endif
