#include "client_ui_fixture.h"
#include <limits>
extern "C" int bf2ClientCheckMain(int, char**)
{
    UiSystem system;
    Bf2Style left("left", reinterpret_cast<FontHandle>(&system.font));
    Bf2RightAlignedStyle right("right", reinterpret_cast<FontHandle>(&system.font));
    Bf2CenterAlignedStyle center("center", reinterpret_cast<FontHandle>(&system.font));
    CharacterData data({'A'});
    const Rect bounds = {0, 0, 100, 100, 0};
    RenderContext context = {};
    // PE 7C17C3/7D1EE0/7C28C7: all three require both offsets without a shadow font.
    for (Bf2Style* style : {&left, static_cast<Bf2Style*>(&right), static_cast<Bf2Style*>(&center)}) {
        for (auto offsets : {std::pair<float,float>(1, 0), {0, 1}, {0, 0}, {1, 1},
                             {std::numeric_limits<float>::quiet_NaN(), 1}}) {
            style->setShadowOffset(offsets.first, offsets.second);
            system.glyphs.clear();
            style->drawText(&system, &data, 0, &bounds, &bounds, &context);
            std::printf("%s offsets=%g,%g draws=%zu\n", style->getName(), offsets.first, offsets.second, system.glyphs.size());
            CHECK(system.glyphs.size() == ((offsets.first != 0 && offsets.second != 0) ? 2u : 1u));
        }
        style->setShadowOffset(0, 0);
        style->setShadowFont(reinterpret_cast<FontHandle>(&system.font));
        system.glyphs.clear();
        style->drawText(&system, &data, 0, &bounds, &bounds, &context);
        CHECK(system.glyphs.size() == 2);
        style->m_shadowFont = 0;
    }
    // Stop at the right walker's payload read: its shipped backward parser can revisit escapes.
    struct PayloadRead {};
    struct EscapeData : CharacterData {
        explicit EscapeData(int sign) : CharacterData({sign}) {}
        int getCharacterElement(System* system, int element, int i) override {
            if (i == 1) throw PayloadRead();
            return CharacterData::getCharacterElement(system, element, i);
        }
    };
    for (int sign : {0xA7, -89}) {
        CharacterData escape({'X', sign});
        system.glyphs.clear();
        left.drawText(&system, &escape, 0, &bounds, &bounds, &context);
        CHECK(system.glyphs == std::vector<int>({'X'}));
        EscapeData backwardEscape(sign);
        system.glyphs.clear();
        bool parsed = false;
        try { right.drawText(&system, &backwardEscape, 0, &bounds, &bounds, &context); }
        catch (const PayloadRead&) { parsed = true; }
        CHECK(parsed && system.glyphs.empty());
        // Center's measure pass consumes the escape; its draw pass still paints it.
        // The first glyph's x therefore reflects only X's measured width.
        CharacterData centeredEscape({sign, 'C', '1', '1', '1', '1', 'X'});
        system.glyphs.clear(); system.glyphX.clear();
        center.drawText(&system, &centeredEscape, 0, &bounds, &bounds, &context);
        CHECK(system.glyphs == centeredEscape.text);
        CHECK(system.glyphX.front() == 46.0f);
    }
    return finish();
}
