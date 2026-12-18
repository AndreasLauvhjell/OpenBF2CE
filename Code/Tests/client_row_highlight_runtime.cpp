#include "client_ui_fixture.h"
extern "C" int bf2ClientCheckMain(int, char**)
{
    BfListBoxData data("rows");
    data.addColumn(10, true, true);
    data.addColumn(10, true, true);
    data.appendCell(0, "first", 1, 1, 1, 1, 0);
    data.appendCell(1, "second", 1, 1, 1, 1, 0);
    auto* first = data.m_columns[0]->cells[0];
    auto* second = data.m_columns[1]->cells[0];
    // PE 7C4B50..7C4B89 returns after the first matching cell, even with more columns.
    CHECK(data.setRowHighlight(0, .1f, .2f, .3f, .4f, 5, 6, 7));
    CHECK(first->field06c && first->highlight.r == .1f && first->highlight.a == .4f);
    CHECK(first->highlightField084 == 5 && first->highlightField088 == 6 && first->highlightField080 == 7);
    CHECK(!second->field06c);
    CHECK(data.setRowHighlight(-1, 1, 1, 1, 1, 1, 1, 1));
    CHECK(!second->field06c);
    // The first column can be too short; the first match can be in a later column.
    data.appendCell(1, "next", 1, 1, 1, 1, 0);
    CHECK(data.setRowHighlight(1, 1, 1, 1, 1, 2, 3, 4));
    CHECK(data.m_columns[1]->cells[1]->field06c);
    for (auto* column : data.m_columns) {
        for (auto* cell : column->cells) delete cell;
        delete column;
    }
    data.m_columns.clear();
    return finish();
}
