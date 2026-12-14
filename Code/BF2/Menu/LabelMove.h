// [CHOSEN, not recovered] 004H "labelmove": centred text starts at ceil((width - lineWidth) / 2 + x), so a
// recorded name can be moved exactly only with the steps retail would take. The centred style notes the two
// numbers while it paints; Bf2MenuMapNode reads them after it recorded a label.

#ifndef MENU_LABELMOVE_H
#define MENU_LABELMOVE_H

namespace dice {
namespace labelmove {

struct Origin
{
    int   lines;            // text lines painted since begin()
    float half;             // (width - lineWidth) * 0.5 of the last line
    float x;                // left edge of the text box
};

inline Origin& origin()
{
    static Origin value;
    return value;
}

inline void begin() { origin().lines = 0; }

inline void note(float half, float x)
{
    Origin& o = origin();
    ++o.lines;
    o.half = half;
    o.x = x;
}

} // namespace labelmove
} // namespace dice

#endif // MENU_LABELMOVE_H
