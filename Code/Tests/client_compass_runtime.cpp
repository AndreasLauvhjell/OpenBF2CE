#include "client_ui_fixture.h"
extern "C" int bf2ClientCheckMain(int, char**)
{
    UiSystem system;
    const Rect bounds = {0, 0, 100, 20, 0};
    RenderContext context = {};
    float value = 2.0f;
    // PE 7CFFE0 stores argument four at C0 (clamp) and three at C1 (wrap).
    Bf2CompassNode compass("compass", 3, true, false);
    compass.m_value = &value;
    compass.setTextureSizeForHud(360, 20);
    compass.setOffsetForHud(180);
    compass.m_texture = 10;
    compass.m_snapTexturePrimary = 20;
    compass.paintSelf(&system, nullptr, &bounds, &bounds, &context);
    CHECK(system.textures == std::vector<TextureHandle>({10, 10}));
    CHECK(system.textureX.front() == -294.0f);
    system.textures.clear(); system.textureX.clear();
    Bf2CompassNode clamped("clamped", 3, false, true);
    clamped.m_value = &value;
    clamped.setTextureSizeForHud(360, 20);
    clamped.setOffsetForHud(180);
    clamped.m_texture = 10;
    clamped.m_snapTexturePrimary = 20;
    clamped.paintSelf(&system, nullptr, &bounds, &bounds, &context);
    CHECK(system.textures == std::vector<TextureHandle>({20}));
    CHECK(system.textureX.front() == -230.0f);
    // The descriptor factory supplies the same defaults as the first case.
    auto* made = static_cast<Bf2CompassNode*>(Bf2CompassNode::getClassType()->create());
    CHECK(!made->m_snapEnabled && made->m_wrapEnabled);
    delete made;
    return finish();
}
