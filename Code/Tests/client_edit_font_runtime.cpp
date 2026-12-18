#include "client_ui_fixture.h"
extern "C" int bf2ClientCheckMain(int, char**)
{
    turnOffAllDebug(DebugTypeError);
    UiSystem system;
    Bf2EditNode edit("edit");
    Bf2HudBuilder builder;
    builder.m_system = &system;
    builder.m_field014 = &edit;
    builder.m_field090 = 99;
    edit.setFontForHud(55, false);
    // PE 797430..797438 stores zero and refuses before touching the edit node.
    CHECK(!builder.setEditNodeFont("missing.dif", true));
    CHECK(builder.m_field090 == 0);
    CHECK(edit.m_font == 55 && !edit.m_outline);
    system.loaded = reinterpret_cast<FontHandle>(&system.font);
    CHECK(builder.setEditNodeFont("present.dif", true));
    CHECK(builder.m_field090 == system.loaded);
    CHECK(edit.m_font == system.loaded && edit.m_outline);
    builder.m_field014 = nullptr;
    system.loaded = 77;
    CHECK(!builder.setEditNodeFont("wrong-node.dif", false));
    CHECK(builder.m_field090 == 77);
    return finish();
}
