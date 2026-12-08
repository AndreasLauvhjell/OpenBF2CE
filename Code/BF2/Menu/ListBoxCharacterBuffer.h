// [CHOSEN, not recovered] Character buffer for one list box row.
// Retail BF2.exe paints and measures a row through a fixed 256-entry stack array (painter at
// 0x7C5C80). Its glyph branch stops at 250 entries and its colour escape branch has no limit at
// all, so a row with many colour escapes writes past the array, and a long row is cut at 250
// entries. This buffer keeps the first 256 entries on the stack, as retail does, and grows on the
// heap past that, so a row is limited only by its width. Retail fix "List box rows are cut at 250
// entries and colour escapes overflow the row buffer" (docs/retail-fixes.md).
#ifndef MENU_LISTBOXCHARACTERBUFFER_H
#define MENU_LISTBOXCHARACTERBUFFER_H

#include <cstddef>
#include <vector>

namespace dice { namespace meme {

class ListBoxCharacterBuffer
{
public:
    // Returns the entry at index, growing the buffer first. A new entry reads 0 (the terminator).
    int& operator[](int index)
    {
        if (index < kFixedEntries) return m_fixed[index];
        const std::size_t extra = static_cast<std::size_t>(index - kFixedEntries);
        if (extra >= m_extra.size()) m_extra.resize(extra + kGrowth, 0);
        return m_extra[extra];
    }

private:
    static const int kFixedEntries = 256;
    static const std::size_t kGrowth = 64;
    int m_fixed[kFixedEntries];
    std::vector<int> m_extra;
};

}} // namespace dice::meme

#endif // MENU_LISTBOXCHARACTERBUFFER_H
