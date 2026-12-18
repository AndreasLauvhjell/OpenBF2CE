// [TEMP] [CHOSEN, not recovered] Retail wrap-probe branches through draw observers only.
// Production source: Menu/Bf2Style.cpp
#include "client_ui_fixture.h"
#include <limits>
struct WrapSystem : UiSystem {
    std::vector<float> glyphY;
    bool drawCharacter(int c, FontHandle font, Quad* quad) override {
        glyphY.push_back(quad->corners[0].y);
        return UiSystem::drawCharacter(c, font, quad);
    }
};
extern "C" int bf2ClientCheckMain(int, char**)
{
    WrapSystem system;
    Bf2Style style("fixture", reinterpret_cast<FontHandle>(&system.font));
    RenderContext context = {};
    Rect bounds = {0, 0, 80, 100, 0};
    // PE 7C16D0 accepts -89 only while probing; 7C192A/31 still accepts both while drawing.
    for (int sign : {-89, 167}) {
        system.glyphs.clear(); system.glyphY.clear();
        CharacterData text({'A', ' ', sign, 'C', '1', '1', '1', '1', 'B'});
        style.drawText(&system, &text, 0, &bounds, &bounds, &context);
        CHECK(system.glyphs.back() == 'B');
        CHECK(system.glyphY.back() == (sign == -89 ? 0 : 12));
    }
    system.glyphs.clear();
    system.glyphY.clear();
    bounds.width = std::numeric_limits<float>::quiet_NaN();
    CharacterData word({'A', ' ', 'B'});
    style.drawText(&system, &word, 0, &bounds, &bounds, &context);
    CHECK(system.glyphs == std::vector<int>({'A', ' ', 'B'}));
    for (float y : system.glyphY) CHECK(y == 0);
    system.glyphs.clear();
    bounds.width = 10;
    bounds.height = std::numeric_limits<float>::quiet_NaN();
    style.drawText(&system, &word, 0, &bounds, &bounds, &context);
    CHECK(system.glyphs == std::vector<int>({'A', 'B'}));
    return finish();
}
