#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Individual source placement [INFERRED] beside BfEditNode.
#include "BfEditNodeInt.h"
#if !DEDICATED
#include "BfEditData.h"
#include "../External/BFMeme/Action.h"
#include "../External/BFMeme/Effect.h"
#include "../External/BFMeme/Pointer.h"
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include "../External/BFMeme/NativeSavedDispatch.h"
#include "../Platform/X87Compat.h"
#include <cstdio>
#include <cstring>
namespace dice { namespace meme {
namespace {
// Source-level extraction of 0x007AAC90 and 0x007ABFA7: retain the font and
// System implementation across the character callback (PE System +74).
void integerGlyphMetrics(System* system, Data* text, int index, FontHandle font, GlyphMetrics* metrics)
{
#if defined(_MSC_VER)
    using Getter = bool (__thiscall*)(System*, int, FontHandle, GlyphMetrics*);
    void* const* const methods = *reinterpret_cast<void* const* const*>(system);
    const Getter getter = reinterpret_cast<Getter>(methods[0x74 / 4]);
#else
    // [CHOSEN, not recovered] Native saved-table ABI under issue #36.
    native_dispatch::SavedVirtual<decltype(&System::getGlyphMetrics)> getter(system, &System::getGlyphMetrics);
#endif
    const int character = text->getCharacter(system, index);
    getter(system, character, font, metrics);
}
}
// BF2.exe 0x007ABB10: the complete BfEditNode block precedes the duplicate state.
BfEditNodeInt::BfEditNodeInt()
    : BfEditNode(), m_integerEditData(nullptr), m_integerString(nullptr), m_integerValue(nullptr),
      m_integerAction(nullptr), m_integerMaxCharacters(4), m_integerFont(0),
      m_integerMinimum(-1), m_integerMaximum(-1), m_integerFirstVisible(0), m_integerCursor(0),
      m_integerBlinkTime(-0.4f), m_integerFocused(false), m_integerPendingInput(0),
      m_integerIgnoreClick(false), m_integerFlag8d(false), m_integerSlowBlink(false),
      m_integerSkipCharacter(false), m_integerRefresh(true), m_integerCachedValue(0) {}
// BF2.exe 0x007AC380
TypeDescriptor* BfEditNodeInt::getClassType()
{
    // Descriptor 0x00934DC0; BF2.exe 0x007AC320 create;
    // BF2.exe 0x007AAE10 addInstance; BF2.exe 0x007AAE20 removeInstance;
    // BF2.exe 0x007AAE30 getInstanceCount; BF2.exe 0x007AAE40 getInstanceSize.
    static ClassTypeDescriptor<BfEditNodeInt, BfEditNode> type("dice::meme::BfEditNodeInt");
    return &type;
}
// BF2.exe 0x007AC380
TypeDescriptor* BfEditNodeInt::getType() { return getClassType(); }
// BF2.exe 0x007AAE40
unsigned int BfEditNodeInt::getObjectSize() { return sizeof(BfEditNodeInt); }
namespace {
// BF2.exe 0x00869CC0
TypeDescriptor* const registeredBfEditNodeIntType = BfEditNodeInt::getClassType();
}
// BF2.exe 0x007AC620: stream the duplicate state, bypassing BfEditNode's visitor.
bool BfEditNodeInt::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamFont(system, &m_integerFont, "Font")) return false;
    if (!stream->streamData(system, m_integerValue, "Int", nullptr)) return false;
    if (!stream->streamData(system, m_integerString, "String", nullptr)) return false;
    if (!stream->streamInt(&m_integerMinimum, "Min value (-1 = no limit)")) return false;
    if (!stream->streamInt(&m_integerMaximum, "Max value (-1 = no limit)")) return false;
    if (!stream->streamAction(system, m_integerAction, "Select action", nullptr)) return false;
    if (!stream->streamData(system, reinterpret_cast<Data*&>(m_integerEditData),
                             "Editbox data", BfEditData::getClassType())) return false;
    if (m_integerEditData) {
        m_integerEditData->m_activeNode = this;
        m_integerEditData->registerNode(this);
    }
    return stream->streamBool(&m_integerFocused, "Focus") != false;
}
// BF2.exe 0x007AA9F0
bool BfEditNodeInt::updateSelf(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    using namespace bf2x87;
    if (!Node::updateSelf(system, state, bounds, delta)) return false;
    const Real time = add(wide(delta), wide(m_integerBlinkTime));
    m_integerBlinkTime = store(time);
    if (!m_integerSlowBlink) {
        if (time >= wide(0.4f)) m_integerBlinkTime = -0.4f;
    } else if (time >= wide(0.8f)) m_integerBlinkTime = -0.8f;
    if (m_integerPendingInput == 1) {
        onEvent1(system, bounds, state, m_integerPendingKey, 1, 1);
        m_integerPendingInput = 0;
    } else if (m_integerPendingInput == 2) {
        onEvent4(system, bounds, state, m_integerPendingCharacter, 1, 1);
        m_integerPendingInput = 0;
    }
    if (!m_integerValue || !m_integerString) return true;
    char text[256];
    if (m_integerRefresh) {
        const int value = toIntTruncate(wideExact(m_integerValue->getFloat(system)));
        std::sprintf(text, "%d", value);
        m_integerString->setString(system, text);
        m_integerRefresh = false;
    }
    if (!m_integerFocused) {
        if (m_integerCachedValue != m_integerValue->getFloat(system)) {
            const int value = toIntTruncate(wideExact(m_integerValue->getFloat(system)));
            std::sprintf(text, "%d", value);
            m_integerString->setString(system, text);
        }
        m_integerCachedValue = m_integerValue->getFloat(system);
        if (m_integerMaximum != -1 || m_integerMinimum != -1) {
            float value = m_integerValue->getFloat(system);
            if (wide(value) > wideExact(m_integerMaximum)) value = static_cast<float>(m_integerMaximum);
            if (wide(value) < wideExact(m_integerMinimum)) value = static_cast<float>(m_integerMinimum);
            m_integerValue->setFloat(system, value);
            const float parsed = m_integerString->getFloat(system);
            const int maximum = m_integerMaximum;
            if (maximum != -1 && wide(parsed) > wideExact(maximum)) {
                std::sprintf(text, "%d", maximum);
                m_integerString->setString(system, text);
            }
        }
    }
    return true;
}
// BF2.exe 0x007AAC50
void BfEditNodeInt::updateVisibleStart(System* system, const Rect* bounds)
{
    using namespace bf2x87;
    if (!m_integerString) return;
    if (m_integerCursor <= m_integerFirstVisible) {
        m_integerFirstVisible = m_integerCursor;
        return;
    }
    float remaining = bounds->width;
    for (int index = m_integerCursor - 1; index >= m_integerFirstVisible; --index) {
        GlyphMetrics metrics;
        integerGlyphMetrics(system, m_integerString, index, m_integerFont, &metrics);
        const Real width = add(add(wide(metrics.rightBearing), wide(metrics.width)), wide(metrics.leftBearing));
        const Real next = sub(wide(remaining), width);
        remaining = store(next);
        if (next <= wide(0.0f)) { m_integerFirstVisible = index + 1; return; }
    }
}
// BF2.exe 0x007ABB80; incoming clip is ignored and glyphs clip to the supplied bounds.
void BfEditNodeInt::paintSelf(System* system, const NodeState*, const Rect* bounds,
                               const Rect*, RenderContext* context)
{
    using namespace bf2x87;
    if (!m_integerString) return;
    float x = bounds->x;
    const float y = bounds->y;
    const float right = store(add(wide(x), wide(bounds->width)));
    const float height = system->getFontHeight(m_integerFont);
    Rect glyph = *bounds;
    int index = m_integerFirstVisible;
    int element = 0;
    int character = m_integerString->getCharacter(system, index);
    while (character) {
        GlyphMetrics metrics;
        system->getGlyphMetrics(character, m_integerFont, &metrics);
        glyph.y = store(add(wide(metrics.verticalOffset), wide(y)));
        glyph.width = metrics.width;
        glyph.height = metrics.height;
        glyph.x = x;
        if (x >= right) break;
        Quad quad(&glyph, bounds);
        if (!drawContextCharacter(context, system, character, m_integerFont, element, &quad)) return;
        if (index == m_integerCursor && m_integerBlinkTime >= 0 && m_integerFocused) {
            glyph.y = y; glyph.width = 2; glyph.height = height;
            Quad cursor(&glyph, nullptr);
            drawContextTexture(context, system, 0, &cursor);
        }
        x = store(add(add(add(wide(metrics.rightBearing), wide(metrics.width)), wide(metrics.leftBearing)), wide(x)));
        ++element;
        character = m_integerString->getCharacter(system, ++index);
    }
    if (index == m_integerCursor && m_integerBlinkTime >= 0 && m_integerFocused) {
        glyph.x = x; glyph.height = height; glyph.y = y; glyph.width = 2;
        Quad cursor(&glyph, nullptr);
        drawContextTexture(context, system, 0, &cursor);
    }
}
// BF2.exe 0x007ABD60
bool BfEditNodeInt::onEvent1(System* system, const Rect* bounds, const NodeState* state,
                              int key, int index, int second)
{
    using namespace bf2x87;
    if (index != 1) return false;
    if (key == 18) {
        if (m_integerAction) {
            const NodeInputEvent event = {1, 0, 0.0f, 0.0f, 0};
            m_integerAction->execute(system, bounds, state, &event);
            if (!m_integerFocused) return false;
            m_integerFocused = false;
            system->unlockPointer();
        }
    } else if (key == 1 && !m_integerIgnoreClick) {
        const float* const pointer = system->getPointerPosition();
        const float x = pointer[0], y = pointer[1];
        const float right = store(add(wide(bounds->width), wide(bounds->x)));
        const float bottom = store(add(wide(bounds->height), wide(bounds->y)));
        const bool wasFocused = m_integerFocused;
        if (x > bounds->x && x < right && y > bounds->y && y < bottom) {
            if (!wasFocused) {
                m_integerFocused = true;
                system->lockPointer();
            }
        } else {
            m_integerFocused = false;
            system->unlockPointer();
            if (wasFocused && m_integerString && m_integerString->getStringLength(system) == 0) {
                const int value = m_integerMinimum != -1 ? m_integerMinimum : 0;
                char text[256]; std::sprintf(text, "%d", value);
                m_integerString->setString(system, text);
            }
            pointerEvent1(system, static_cast<Pointer*>(system->getPointerObject()), 1, 1, second);
            return false;
        }
    }
    if (!m_integerFocused || !m_integerString || !m_integerValue) return false;
    const int length = m_integerString->getStringLength(system);
    switch (key) {
    case 1:
        if (m_integerIgnoreClick) m_integerIgnoreClick = false;
        else {
            const float* const pointer = system->getPointerPosition();
            float offset = store(sub(wide(bounds->x), wide(pointer[0])));
            if (offset < 0) offset = store(mul(wide(offset), wide(-1.0f)));
            float remaining = bounds->width;
            int position = 0;
            for (; position < length; ++position) {
                GlyphMetrics metrics;
                integerGlyphMetrics(system, m_integerString, position, m_integerFont, &metrics);
                const Real width = add(add(wide(metrics.rightBearing), wide(metrics.width)), wide(metrics.leftBearing));
                const Real next = sub(wide(remaining), width);
                remaining = store(next);
                if (next <= sub(wide(bounds->width), wide(offset))) {
                    m_integerCursor = position;
                    updateVisibleStart(system, bounds);
                    break;
                }
            }
            if (position == length) { m_integerCursor = position; updateVisibleStart(system, bounds); }
        }
        break;
    case 5: if (m_integerCursor > 0) --m_integerCursor; break;
    case 7: if (m_integerCursor < length) ++m_integerCursor; break;
    case 9: m_integerCursor = 0; updateVisibleStart(system, bounds); break;
    case 10: m_integerCursor = length - 1; updateVisibleStart(system, bounds); break;
    case 14:
    case 15:
        if ((key == 14 && m_integerCursor < length) || (key == 15 && m_integerCursor > 0)) {
            char* buffer = static_cast<char*>(::operator new(length + 1));
            m_integerString->getString(system, buffer, length + 1);
            if (key == 14) std::memmove(buffer + m_integerCursor, buffer + m_integerCursor + 1, length - m_integerCursor);
            else std::memmove(buffer + m_integerCursor - 1, buffer + m_integerCursor, length - m_integerCursor + 1);
            m_integerString->setString(system, buffer);
            ::operator delete(buffer); buffer = nullptr;
            if (key == 15) --m_integerCursor;
            float value = m_integerString->getFloat(system);
            if (m_integerString->getStringLength(system) == 0)
                value = m_integerMinimum == -1 ? 0.0f : static_cast<float>(m_integerMinimum);
            m_integerValue->setFloat(system, value);
            m_integerCachedValue = m_integerValue->getFloat(system);
        }
        break;
    case 16: return true;
    case 17: if (m_integerIgnoreClick) m_integerIgnoreClick = false; break;
    default: break;
    }
    updateVisibleStart(system, bounds);
    return true;
}
// BF2.exe 0x007AC1D0; only ASCII decimal digits are accepted.
bool BfEditNodeInt::onEvent4(System* system, const Rect* bounds, const NodeState*, int character, int, int)
{
    if (!m_integerFocused || !m_integerString || !m_integerValue || character == 13 || character == 27 ||
        character < '0' || character > '9') return false;
    if (m_integerSlowBlink && m_integerSkipCharacter) { m_integerSkipCharacter = false; return false; }
    m_integerSkipCharacter = !m_integerSkipCharacter;
    const int length = m_integerString->getStringLength(system);
    if (m_integerMaxCharacters > 0 && length + 1 > m_integerMaxCharacters) return false;
    char* buffer = static_cast<char*>(::operator new(length + 2));
    m_integerString->getString(system, buffer, length + 2);
    std::memmove(buffer + m_integerCursor + 1, buffer + m_integerCursor, length - m_integerCursor + 1);
    buffer[m_integerCursor] = static_cast<char>(character);
    m_integerString->setString(system, buffer);
    ::operator delete(buffer); buffer = nullptr;
#if defined(_MSC_VER)
    using Setter = bool (__thiscall*)(Data*, System*, float);
    void* const* const methods = *reinterpret_cast<void* const* const*>(m_integerValue);
    const Setter setter = reinterpret_cast<Setter>(methods[0x4C / 4]);
#else
    // [CHOSEN, not recovered] Native saved-table ABI under issue #36.
    native_dispatch::SavedVirtual<decltype(&Data::setFloat)> setter(m_integerValue, &Data::setFloat);
#endif
    const float value = m_integerString->getFloat(system);
    setter(m_integerValue, system, value);
    m_integerCachedValue = m_integerValue->getFloat(system);
    if (length != m_integerString->getStringLength(system)) {
        ++m_integerCursor;
        updateVisibleStart(system, bounds);
    }
    return true;
}
#if defined(_M_IX86)
static_assert(sizeof(BfEditNodeInt) == 152, "client BfEditNodeInt storage");
#endif
} }
#endif
