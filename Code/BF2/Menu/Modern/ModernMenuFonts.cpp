// The typefaces of the retail Flash menu. mainMenu.swf holds their outlines as DefineFont2 tags.
// The outlines are copied into TrueType fonts in memory, so no font file ships with the menu.
//
// The retail menu draws its text with the game's bitmap fonts. Their advance widths match these
// outlines to a fraction of a pixel:
//   StandardText_13       Helvetica Condensed            14 px em
//   StandardTextBold_13   TradeGothic LT BdCondTwenty    14.7 px em
//   StandardTextBold_15   TradeGothic LT BdCondTwenty    16.7 px em
//   DynamicText_11        Helvetica                      13 px em

#include "ModernMenuFonts.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace openbf2 { namespace modernmenu {
namespace {

struct Point
{
    int x, y;
    bool onCurve;
};

using Contour = std::vector<Point>;

struct SwfGlyph
{
    std::vector<Contour> contours;
    int code = 0;
    int advance = 0;
};

struct SwfFont
{
    std::vector<SwfGlyph> glyphs;
    int ascent = 0;
    int descent = 0;
};

class Reader
{
public:
    Reader(const uint8_t* data, size_t size) : m_data(data), m_size(size) {}

    bool failed() const { return m_failed; }
    uint32_t bits(int count)
    {
        uint32_t value = 0;
        for (int i = 0; i < count; ++i, ++m_bit)
        {
            if ((m_bit >> 3) >= m_size)
            {
                m_failed = true;
                return 0;
            }
            value = (value << 1) | ((m_data[m_bit >> 3] >> (7 - (m_bit & 7))) & 1u);
        }
        return value;
    }
    int signedBits(int count)
    {
        uint32_t value = bits(count);
        if (count > 0 && (value & (1u << (count - 1))))
            value |= ~0u << count;
        return static_cast<int>(value);
    }

private:
    const uint8_t* m_data;
    size_t m_size;
    size_t m_bit = 0;
    bool m_failed = false;
};

uint32_t le(const uint8_t* p, int bytes)
{
    uint32_t value = 0;
    for (int i = bytes - 1; i >= 0; --i)
        value = (value << 8) | p[i];
    return value;
}

// A SHAPE record of a glyph. SWF has y down, TrueType y up.
bool readShape(const uint8_t* data, size_t size, std::vector<Contour>& contours)
{
    Reader reader(data, size);
    const int fillBits = reader.bits(4);
    const int lineBits = reader.bits(4);
    int x = 0, y = 0;
    const auto open = [&]() -> Contour& {
        if (contours.empty())
            contours.push_back(Contour{ { 0, 0, true } });
        return contours.back();
    };
    while (!reader.failed())
    {
        if (!reader.bits(1))
        {
            const int flags = reader.bits(5);
            if (!flags)
                return !reader.failed();
            if (flags & 1)
            {
                const int count = reader.bits(5);
                x = reader.signedBits(count);
                y = reader.signedBits(count);
                contours.push_back(Contour{ { x, -y, true } });
            }
            if (flags & 2)
                reader.bits(fillBits);
            if (flags & 4)
                reader.bits(fillBits);
            if (flags & 8)
                reader.bits(lineBits);
            if (flags & 16)
                return false; // new styles do not occur in glyphs
        }
        else if (reader.bits(1))
        {
            Contour& contour = open();
            const int count = reader.bits(4) + 2;
            if (reader.bits(1))
            {
                x += reader.signedBits(count);
                y += reader.signedBits(count);
            }
            else if (reader.bits(1))
                y += reader.signedBits(count);
            else
                x += reader.signedBits(count);
            contour.push_back({ x, -y, true });
        }
        else
        {
            Contour& contour = open();
            const int count = reader.bits(4) + 2;
            x += reader.signedBits(count);
            y += reader.signedBits(count);
            contour.push_back({ x, -y, false });
            x += reader.signedBits(count);
            y += reader.signedBits(count);
            contour.push_back({ x, -y, true });
        }
    }
    return false;
}

// The body of a DefineFont2 tag.
bool readFont(const uint8_t* b, size_t size, SwfFont& font)
{
    if (size < 7)
        return false;
    const int flags = b[2];
    const size_t nameLength = b[4];
    size_t p = 5 + nameLength;
    if (p + 2 > size)
        return false;
    const size_t count = le(b + p, 2);
    p += 2;
    const size_t base = p;
    const int offsetSize = (flags & 0x08) ? 4 : 2;
    const int codeSize = (flags & 0x04) ? 2 : 1;
    if (!(flags & 0x80) || base + (count + 1) * offsetSize > size)
        return false;
    std::vector<size_t> offsets(count + 1);
    for (size_t i = 0; i <= count; ++i)
        offsets[i] = le(b + base + i * offsetSize, offsetSize);
    const size_t codes = base + offsets[count];
    size_t layout = codes + count * codeSize;
    if (codes > size || layout + 6 + count * 2 > size)
        return false;
    font.ascent = static_cast<int16_t>(le(b + layout, 2));
    font.descent = static_cast<int16_t>(le(b + layout + 2, 2));
    layout += 6;
    font.glyphs.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        SwfGlyph& glyph = font.glyphs[i];
        glyph.code = static_cast<int>(le(b + codes + i * codeSize, codeSize));
        glyph.advance = static_cast<int16_t>(le(b + layout + i * 2, 2));
        if (offsets[i] > offsets[i + 1] || base + offsets[i + 1] > size
            || !readShape(b + base + offsets[i], offsets[i + 1] - offsets[i], glyph.contours))
            return false;
    }
    return true;
}

// The DefineFont2 of this typeface with the most glyphs.
bool findFont(const std::string& swf, const char* name, SwfFont& font)
{
    const uint8_t* d = reinterpret_cast<const uint8_t*>(swf.data());
    const size_t size = swf.size();
    // Uncompressed files only; the retail menu is one.
    if (size < 13 || swf.compare(0, 3, "FWS") != 0)
        return false;
    size_t i = 8 + (5 + (d[8] >> 3) * 4 + 7) / 8 + 4;
    const uint8_t* best = nullptr;
    size_t bestSize = 0, bestCount = 0;
    const std::string wanted = name;
    while (i + 2 <= size)
    {
        const uint32_t header = le(d + i, 2);
        i += 2;
        const int tag = header >> 6;
        size_t length = header & 63;
        if (length == 63)
        {
            if (i + 4 > size)
                break;
            length = le(d + i, 4);
            i += 4;
        }
        if (tag == 0 || length > size - i)
            break;
        const uint8_t* b = d + i;
        i += length;
        if (tag != 48 || length < 7)
            continue;
        const size_t nameLength = b[4];
        if (5 + nameLength + 2 > length)
            continue;
        std::string found(reinterpret_cast<const char*>(b + 5), nameLength);
        found = found.substr(0, found.find('\0'));
        const size_t count = le(b + 5 + nameLength, 2);
        if (found == wanted && count > bestCount)
        {
            best = b;
            bestSize = length;
            bestCount = count;
        }
    }
    return best && readFont(best, bestSize, font);
}

using Bytes = std::vector<uint8_t>;

void put8(Bytes& out, int value) { out.push_back(static_cast<uint8_t>(value)); }
void put16(Bytes& out, int value)
{
    put8(out, value >> 8);
    put8(out, value);
}
void put32(Bytes& out, uint32_t value)
{
    put16(out, static_cast<int>(value >> 16));
    put16(out, static_cast<int>(value & 0xffff));
}

struct Box
{
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

// One simple glyph of the glyf table, with 16 bit coordinate steps.
Box writeGlyph(const SwfGlyph& glyph, Bytes& out, int& points, int& contourCount)
{
    std::vector<Contour> contours;
    for (Contour contour : glyph.contours)
    {
        if (contour.size() > 1 && contour.back().onCurve && contour.front().x == contour.back().x
            && contour.front().y == contour.back().y)
            contour.pop_back();
        if (contour.size() > 1)
            contours.push_back(std::move(contour));
    }
    Box box;
    points = 0;
    contourCount = static_cast<int>(contours.size());
    if (contours.empty())
        return box;
    box = { 32767, 32767, -32768, -32768 };
    for (const Contour& contour : contours)
        for (const Point& point : contour)
        {
            box.x0 = (std::min)(box.x0, point.x);
            box.y0 = (std::min)(box.y0, point.y);
            box.x1 = (std::max)(box.x1, point.x);
            box.y1 = (std::max)(box.y1, point.y);
            ++points;
        }
    put16(out, contourCount);
    put16(out, box.x0);
    put16(out, box.y0);
    put16(out, box.x1);
    put16(out, box.y1);
    int end = -1;
    for (const Contour& contour : contours)
    {
        end += static_cast<int>(contour.size());
        put16(out, end);
    }
    put16(out, 0); // no instructions
    for (const Contour& contour : contours)
        for (const Point& point : contour)
            put8(out, point.onCurve ? 1 : 0);
    for (int axis = 0; axis < 2; ++axis)
    {
        int last = 0;
        for (const Contour& contour : contours)
            for (const Point& point : contour)
            {
                const int value = axis ? point.y : point.x;
                put16(out, value - last);
                last = value;
            }
    }
    while (out.size() % 4)
        put8(out, 0);
    return box;
}

// A format 4 character map with one segment per character.
Bytes writeCmap(const std::vector<std::pair<int, int>>& map)
{
    const int segments = static_cast<int>(map.size()) + 1;
    int power = 1, selector = 0;
    while (power * 2 <= segments)
    {
        power *= 2;
        ++selector;
    }
    Bytes out;
    put16(out, 0);
    put16(out, 1);
    put16(out, 3); // Windows, Unicode BMP
    put16(out, 1);
    put32(out, 12);
    put16(out, 4);
    put16(out, 16 + segments * 8);
    put16(out, 0);
    put16(out, segments * 2);
    put16(out, power * 2);
    put16(out, selector);
    put16(out, (segments - power) * 2);
    for (const auto& entry : map)
        put16(out, entry.first);
    put16(out, 0xffff);
    put16(out, 0);
    for (const auto& entry : map)
        put16(out, entry.first);
    put16(out, 0xffff);
    for (const auto& entry : map)
        put16(out, entry.second - entry.first);
    put16(out, 1);
    for (int i = 0; i < segments; ++i)
        put16(out, 0);
    return out;
}

Bytes writeTrueType(const SwfFont& font)
{
    Bytes glyf, loca, hmtx;
    std::vector<std::pair<int, int>> map;
    Box all;
    int maxPoints = 0, maxContours = 0, maxAdvance = 512;
    // Glyph 0 is the empty "missing" glyph.
    put32(loca, 0);
    put32(loca, 0);
    put16(hmtx, 512);
    put16(hmtx, 0);
    for (size_t i = 0; i < font.glyphs.size(); ++i)
    {
        const SwfGlyph& glyph = font.glyphs[i];
        int points = 0, contours = 0;
        const Box box = writeGlyph(glyph, glyf, points, contours);
        put32(loca, static_cast<uint32_t>(glyf.size()));
        put16(hmtx, glyph.advance);
        put16(hmtx, box.x0);
        all.x0 = (std::min)(all.x0, box.x0);
        all.y0 = (std::min)(all.y0, box.y0);
        all.x1 = (std::max)(all.x1, box.x1);
        all.y1 = (std::max)(all.y1, box.y1);
        maxPoints = (std::max)(maxPoints, points);
        maxContours = (std::max)(maxContours, contours);
        maxAdvance = (std::max)(maxAdvance, glyph.advance);
        if (glyph.code > 0 && glyph.code < 0xffff)
            map.push_back({ glyph.code, static_cast<int>(i) + 1 });
    }
    std::sort(map.begin(), map.end());
    map.erase(std::unique(map.begin(), map.end(),
                  [](const std::pair<int, int>& a, const std::pair<int, int>& b) { return a.first == b.first; }),
        map.end());
    const int glyphCount = static_cast<int>(font.glyphs.size()) + 1;

    Bytes head;
    put32(head, 0x00010000);
    put32(head, 0x00010000);
    put32(head, 0); // checksum, not read
    put32(head, 0x5f0f3cf5);
    put16(head, 0);
    put16(head, 1024); // units per em of DefineFont2
    for (int i = 0; i < 4; ++i)
        put32(head, 0); // dates
    put16(head, all.x0);
    put16(head, all.y0);
    put16(head, all.x1);
    put16(head, all.y1);
    put16(head, 0);
    put16(head, 8);
    put16(head, 2);
    put16(head, 1); // long loca offsets
    put16(head, 0);

    Bytes hhea;
    put32(hhea, 0x00010000);
    put16(hhea, font.ascent);
    put16(hhea, -font.descent);
    put16(hhea, 0);
    put16(hhea, maxAdvance);
    put16(hhea, 0);
    put16(hhea, 0);
    put16(hhea, all.x1);
    put16(hhea, 1);
    for (int i = 0; i < 7; ++i)
        put16(hhea, 0);
    put16(hhea, glyphCount);

    Bytes maxp;
    put32(maxp, 0x00010000);
    put16(maxp, glyphCount);
    put16(maxp, maxPoints);
    put16(maxp, maxContours);
    put16(maxp, 0);
    put16(maxp, 0);
    put16(maxp, 2);
    for (int i = 0; i < 8; ++i)
        put16(maxp, 0);

    // In tag order.
    const std::pair<const char*, Bytes> tables[] = { { "cmap", writeCmap(map) }, { "glyf", glyf },
        { "head", head }, { "hhea", hhea }, { "hmtx", hmtx }, { "loca", loca }, { "maxp", maxp } };
    const int tableCount = 7;
    Bytes out;
    put32(out, 0x00010000);
    put16(out, tableCount);
    put16(out, 64);
    put16(out, 2);
    put16(out, tableCount * 16 - 64);
    size_t offset = 12 + tableCount * 16;
    for (const auto& table : tables)
    {
        for (int i = 0; i < 4; ++i)
            put8(out, table.first[i]);
        put32(out, 0); // checksum, not read
        put32(out, static_cast<uint32_t>(offset));
        put32(out, static_cast<uint32_t>(table.second.size()));
        offset += (table.second.size() + 3) & ~static_cast<size_t>(3);
    }
    for (const auto& table : tables)
    {
        out.insert(out.end(), table.second.begin(), table.second.end());
        while (out.size() % 4)
            put8(out, 0);
    }
    return out;
}

} // namespace

bool buildMovieFont(const std::string& swf, const char* typeface, std::vector<uint8_t>& out)
{
    SwfFont font;
    if (!findFont(swf, typeface, font))
        return false;
    out = writeTrueType(font);
    return true;
}

} } // namespace openbf2::modernmenu
