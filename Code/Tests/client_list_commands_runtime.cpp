#include "client_ui_fixture.h"
#include "../BF2/Core/EventManager.h"
namespace { bool __fastcall acceptCommand(const std::string&) { std::abort(); } }
extern "C" int bf2ClientCheckMain(int, char**)
{
    turnOffAllDebug(DebugTypeError);
    EventManager events;
    eventManager = &events;
    UiSystem system;
    HudInformationLayer layer;
    auto* saved = g_hudInformationLayer;
    g_hudInformationLayer = &layer;
    layer.registerStringFunction("executeConsoleCommand", acceptCommand);
    Bf2NewListBoxNode node("list");
    Bf2HudBuilder builder;
    builder.m_system = &system;
    builder.m_field014 = &node;
    // Observe all four slots and the recursive first-install path without executing a command.
    CHECK(builder.setListNodeConCmd(1, "first"));
    CHECK(builder.setListNodeConCmd(2, "second"));
    CHECK(builder.setListNodeConCmd(3, "third"));
    CHECK(builder.setListNodeConCmd(4, "fourth"));
    CHECK(node.m_focusAction && node.m_selectAction && node.m_field04c && node.m_field054);
    CHECK(node.m_focusAction != node.m_selectAction);
    CHECK(node.m_field04c != node.m_selectAction && node.m_field054 != node.m_selectAction);
    CHECK(!builder.setListNodeConCmd(0, "invalid"));
    CHECK(!builder.setListNodeConCmd(5, "invalid"));
    CHECK(builder.setListNodeConCmd(3, "third again"));
    g_hudInformationLayer = saved;
    return finish();
}
