// [TEMP] [CHOSEN, not recovered] Fractional pointer/width boundaries, without polling an input device.
// Production source: Menu/BfNewListBoxNode.cpp
#include "client_ui_fixture.h"
extern "C" int bf2ClientCheckMain(int, char**)
{
    UiSystem system;
    Bf2NewListBoxNode node("fixture");
    BfListBoxData data("fixture");
    node.m_data = &data; data.m_node = &node;
    data.appendCell(0, "A", 1, 1, 1, 1, 0);
    data.m_row = 0;
    node.m_rowCount = 1; node.m_visibleRows = 0; node.m_firstRow = 1;
    node.m_borderWidth = 0;
    node.m_field074 = true;
    node.m_field028 = 100.5f;
    system.getPointerPosition()[1] = .3f;
    Rect bounds = {0, 0, 200, 100.2f, 0};
    // At 24 bits fabs(100.5)-fabs(.3) equals the stored step, so no row is consumed.
    CHECK(node.updateSelf(&system, nullptr, &bounds, 0));
    CHECK(node.m_firstRow == 1 && node.m_field028 == 100.5f);
    // A larger movement still takes the downward-row path and updates the grab point.
    node.m_firstRow = 1; node.m_field028 = 100.5f;
    system.getPointerPosition()[1] = .1f;
    CHECK(node.updateSelf(&system, nullptr, &bounds, 0));
    CHECK(node.m_firstRow == 0 && node.m_field028 == .1f);
    node.m_field074 = false; node.m_field07c = true; node.m_field080 = 0;
    node.m_field028 = 10.1f;
    data.m_columns[0]->width = 50;
    system.getPointerPosition()[0] = .1000005f;
    // Exact subtraction is just below 10; retail rounds it to 10 before floor.
    CHECK(node.updateSelf(&system, nullptr, &bounds, 0));
    CHECK(data.m_columns[0]->width == 40);
    return finish();
}
