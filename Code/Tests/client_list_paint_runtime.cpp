// [TEMP] [CHOSEN, not recovered] Observe production list submissions and reentrant data reads.
// Production source: Menu/BfNewListBoxNode.cpp
#include "client_ui_fixture.h"
struct PaintSystem : UiSystem {
    Bf2NewListBoxNode* node = nullptr;
    bool changeFrame = false;
    std::vector<Quad> quads;
    std::vector<float> glyphY;
    bool drawTexture(TextureHandle, Quad* quad) override {
        quads.push_back(*quad);
        if (changeFrame && quads.size() == 2) node->m_frame = {0, 1, 0, 1};
        return true;
    }
    bool getGlyphMetrics(int c, FontHandle, GlyphMetrics* m) override {
        *m = {1, 8, 1, 10, c == 'B' ? 3.0f : 2.0f};
        return true;
    }
    bool drawCharacter(int c, FontHandle font, Quad* quad) override {
        glyphY.push_back(quad->corners[0].y);
        return UiSystem::drawCharacter(c, font, quad);
    }
};
struct PaintData : BfListBoxData {
    using BfListBoxData::BfListBoxData;
    bool disable = false;
    int getCharacterElement(System* system, int row, int index) override {
        if (disable) m_activeColumn->enabled = false;
        return BfListBoxData::getCharacterElement(system, row, index);
    }
};
extern "C" int bf2ClientCheckMain(int, char**)
{
    PaintSystem system;
    Bf2NewListBoxNode node("fixture");
    system.node = &node;
    PaintData data("fixture");
    node.m_data = &data;
    data.m_node = &node;
    node.m_width = 200; // updateSelf's cached width is a precondition of getAvailableWidth.
    for (auto& font : node.m_fonts) font = reinterpret_cast<FontHandle>(&system.font);
    node.m_top = node.m_bottom = node.m_left = node.m_right = 0;
    node.m_spacing = 0;
    node.m_rowHeight = 10;
    node.m_border = false;
    data.m_visibleRows = 1;
    data.appendCell(0, "AB", 1, 1, 1, 1, 0);
    data.m_columns[0]->cells[0]->field068 = 0;
    data.setRowHighlight(0, .1f, .2f, .3f, 1, 0, 0, 10);
    Rect bounds = {0, 3, 200, 100, 0};
    RenderContext context = {};
    node.paintSelf(&system, nullptr, &bounds, &bounds, &context);
    CHECK(system.quads.size() == 3 && system.glyphs.size() == 2);
    CHECK(system.quads[1].corners[0].y == 3 && system.quads[1].corners[2].y == 13);
    for (const auto& corner : system.quads[2].corners) CHECK(corner.y == 13);
    system.quads.clear(); system.glyphs.clear();
    data.disable = true;
    node.paintSelf(&system, nullptr, &bounds, &bounds, &context);
    CHECK(system.glyphs.empty()); // PE 7C7161 rechecks after the data callback.
    CHECK(node.m_visibleRows == 1); // refusal still finishes the row.
    data.disable = false; data.m_columns[0]->enabled = true;
    data.m_columns[0]->cells[0]->field06c = false;
    system.quads.clear();
    node.m_border = true; node.m_top = node.m_bottom = node.m_left = node.m_right = 1;
    node.m_frame = {1, 0, 0, 1};
    system.changeFrame = true;
    node.paintSelf(&system, nullptr, &bounds, &bounds, &context);
    CHECK(system.quads.size() == 5 && node.m_frame.g == 1);
    for (unsigned i = 1; i <= 4; ++i)
        for (const auto& corner : system.quads[i].corners)
            CHECK(corner.color.r == 1 && corner.color.g == 0);
    system.changeFrame = false; node.m_border = false;
    node.m_top = node.m_bottom = 0;
    system.glyphY.clear();
    bounds.y = 16777216;
    node.paintSelf(&system, nullptr, &bounds, &bounds, &context);
    CHECK(system.glyphY.size() == 2 && system.glyphY[1] == 16777216);
    return finish();
}
