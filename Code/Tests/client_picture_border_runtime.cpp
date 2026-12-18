// [TEMP] [CHOSEN, not recovered] Draw-submission callbacks only; no window or renderer starts.
// Production source: Menu/Bf2PictureNode.cpp
#include "client_ui_fixture.h"
#include "../BF2/Menu/Bf2PictureNode.h"
struct BorderSystem : UiSystem {
    Bf2PictureNode* node = nullptr;
    bool mutate = false;
    std::vector<Quad> quads;
    bool drawTexture(TextureHandle, Quad* quad) override {
        quads.push_back(*quad);
        if (mutate) {
            if (quads.size() == 2) node->setBorderForHud(1, 2, 3, 1);
            if (quads.size() == 3) node->setBorderForHud(1, 4, 3, 5);
            if (quads.size() == 4) node->setBorderForHud(6, 4, 7, 5);
        }
        return true;
    }
};
extern "C" int bf2ClientCheckMain(int, char**)
{
    BorderSystem system;
    Bf2PictureNode node("fixture");
    system.node = &node;
    const Rect bounds = {0, 0, 100, 100, 0};
    RenderContext context = {};
    node.setBorderForHud(1, 1, 1, 1);
    node.paintSelf(&system, nullptr, &bounds, &bounds, &context);
    CHECK(system.quads.size() == 5);
    CHECK(system.quads[2].corners[0].x == 99 && system.quads[2].corners[0].y == 1);
    CHECK(system.quads[3].corners[0].y == 99 && system.quads[4].corners[1].x == 1);
    system.quads.clear();
    system.mutate = true;
    node.paintSelf(&system, nullptr, &bounds, &bounds, &context);
    CHECK(system.quads.size() == 5);
    // PE 7ACD00/2E, 7ACD98/B7 and 7ACE2C/4B reload the next strip's dimensions.
    CHECK(system.quads[1].corners[2].y == 1);
    CHECK(system.quads[2].corners[0].x == 98 && system.quads[2].corners[0].y == 3);
    CHECK(system.quads[3].corners[0].y == 95 && system.quads[3].corners[1].x == 96);
    CHECK(system.quads[4].corners[0].y == 7 && system.quads[4].corners[1].x == 6);
    return finish();
}
