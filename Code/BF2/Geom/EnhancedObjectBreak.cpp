// [CHOSEN, not recovered] See EnhancedObjectBreak.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedObjectBreak.h"
#include "EnhancedRealLight.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx/BlockDecode.h"
#include "../Platform/Gfx/BlockFormats.h"
#include "../RendDX9/Texture.h"
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <tuple>

namespace dice { namespace hfe { namespace geom {

namespace {

const int kSide = 64;                   // texels of a tile
const int kMips = 5;                    // of a tile of a page, as many as the page has in its file
const int kPageBytes = 5456;            // BC3 or BC7: (256 + 64 + 16 + 4 + 1) blocks of 16 bytes
const int kGroundBytes = kSide * kSide;
const int kPageWidth = 8192;            // of every page in its file; texture quality Medium and Low leave out the largest mip levels
const unsigned int kTilesPerView = 48;
enum Kind { KindPage = 0, KindGround = 2 };

struct Use                              // the light of one tile without one object
{
    int object;
    std::size_t at;                     // in Breaks::data
};

struct Tile
{
    int kind, page, x, y;
    std::vector<Use> uses;
    std::vector<unsigned char> whole;   // the light with everything whole, read from the texture before the first change
    bool waits = false;
};

struct Breaks
{
    std::mutex mutex;                   // the files are read by the thread that loads, the states come from the game thread, the draw thread writes the textures
    // The states. They may come before the files are read, so they are kept by name.
    std::string stateLevel;
    std::set<std::string> broken;
    bool changed = false;
    // The files
    std::string level;
    EnhancedBreakNames names;
    std::vector<dx9rend::EngineTexture*> pages;     // borrowed
    std::vector<unsigned char> data;
    bool newBlocks = false;             // the tiles of pages are BC7 (OBJBRK03). Else BC3, as in every file before 2026-12-29
    std::vector<Tile> tiles;
    std::unordered_map<int, std::vector<int>> tilesOf;
    // What the textures show, or will show when `waiting` is empty
    std::set<int> shown;
    std::vector<int> waiting;
    unsigned int groundSerial = 0;
} g_breaks;

int bytesOf(int kind) { return kind == KindPage ? kPageBytes : kGroundBytes; }

void forget()                           // under the mutex
{
    g_breaks.level.clear();
    g_breaks.names.clear();
    g_breaks.pages.clear();
    std::vector<unsigned char>().swap(g_breaks.data);
    std::vector<Tile>().swap(g_breaks.tiles);
    g_breaks.tilesOf.clear();
    g_breaks.shown.clear();
    g_breaks.waiting.clear();
    g_breaks.groundSerial = 0;
}

// 0 = read, else the reason for the log. Under the mutex.
const char* readBreaks(const std::string& file)
{
    ::renddx9abi::EngineStream stream;
    if (!stream.open(file, 2, 0, 0)) return "no file";
    const int size = stream.getSize();
    if (size < 12) return "cut off";
    std::vector<unsigned char>& data = g_breaks.data;
    data.resize(static_cast<std::size_t>(size));
    if (stream.read(data.data(), static_cast<unsigned int>(size)) != static_cast<unsigned int>(size)) return "cut off";
    g_breaks.newBlocks = std::memcmp(data.data(), "OBJBRK03", 8) == 0;
    if (!g_breaks.newBlocks && std::memcmp(data.data(), "OBJBRK02", 8) != 0) return "not a list of changes";

    std::size_t at = 8;
    const auto number = [&](int& out)
    {
        if (data.size() - at < 4) return false;
        std::int32_t value;
        std::memcpy(&value, &data[at], 4);
        out = value;
        at += 4;
        return true;
    };
    std::map<std::tuple<int, int, int, int>, int> known;
    int objects = 0;
    if (!number(objects) || objects < 0) return "cut off";
    for (int o = 0; o < objects; ++o)
    {
        int object = 0, count = 0;
        if (!number(object) || !number(count) || count < 0) return "cut off";
        for (int i = 0; i < count; ++i)
        {
            int kind = 0, page = 0, x = 0, y = 0;
            if (!number(kind) || !number(page) || !number(x) || !number(y)) return "cut off";
            if (kind != KindPage && kind != KindGround) return "an unknown kind of tile";
            if (page < 0 || x < 0 || y < 0 || x % kSide != 0 || y % kSide != 0) return "a bad place of a tile";
            if (kind == KindPage && (page >= static_cast<int>(g_breaks.pages.size()) || !g_breaks.pages[page])) return "a tile of a page that is not there";
            if (data.size() - at < static_cast<std::size_t>(bytesOf(kind))) return "cut off";
            const auto place = known.insert({ std::make_tuple(kind, page, x, y), static_cast<int>(g_breaks.tiles.size()) });
            if (place.second)
            {
                Tile tile;
                tile.kind = kind;
                tile.page = page;
                tile.x = x;
                tile.y = y;
                g_breaks.tiles.push_back(tile);
            }
            const int index = place.first->second;
            g_breaks.tiles[index].uses.push_back({ object, at });
            g_breaks.tilesOf[object].push_back(index);
            at += static_cast<std::size_t>(bytesOf(kind));
        }
    }
    return 0;
}

// Sum of the 16 texels of a block of one channel (the first 8 bytes of BC3).
int brightness(const unsigned char* block)
{
    const int a = block[0], b = block[1];
    int value[8] = { a, b };
    for (int i = 2; i < 8; ++i) value[i] = a > b ? ((8 - i) * a + (i - 1) * b) / 7 : i < 6 ? ((6 - i) * a + (i - 1) * b) / 5 : i == 6 ? 0 : 255;
    std::uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= static_cast<std::uint64_t>(block[2 + i]) << (8 * i);
    int sum = 0;
    for (int i = 0; i < 16; ++i) sum += value[(bits >> (3 * i)) & 7];
    return sum;
}

// The same for green (the last 8 bytes), three times as large.
int skyLight(const unsigned char* block)
{
    const int a = ((block[1] & 7) << 3) | (block[0] >> 5), b = ((block[3] & 7) << 3) | (block[2] >> 5);
    const int value[4] = { 3 * a, 3 * b, 2 * a + b, a + 2 * b };
    int sum = 0;
    for (int i = 0; i < 16; ++i) sum += value[(block[4 + i / 4] >> (2 * (i % 4))) & 3];
    return sum;
}

// Sun and sky of a BC7 block. Its channels share their bits, so the block goes as a whole.
int allLight(const unsigned char* block)
{
    unsigned char texel[16][4];
    bf2blocks::decodeBC7(block, texel);
    int sum = 0;
    for (const auto& t : texel) sum += t[3] + t[1];
    return sum;
}

// The light of the tile now. Two broken things at one tile: each file part knows only one of them, so the brighter one counts, per texel on the ground and per block in a page.
std::vector<unsigned char> lightOf(const Tile& tile)
{
    std::vector<unsigned char> out;
    const int bytes = bytesOf(tile.kind);
    for (const Use& use : tile.uses)
    {
        if (!g_breaks.shown.count(use.object)) continue;
        const unsigned char* const light = &g_breaks.data[use.at];
        if (out.empty()) out.assign(light, light + bytes);
        else if (tile.kind == KindGround)
            for (int i = 0; i < bytes; ++i) out[i] = (std::max)(out[i], light[i]);
        else
            for (int i = 0; i < bytes; i += 16)
            {
                if (g_breaks.newBlocks)
                {
                    if (allLight(light + i) > allLight(&out[i])) std::memcpy(&out[i], light + i, 16);
                    continue;
                }
                if (brightness(light + i) > brightness(&out[i])) std::memcpy(&out[i], light + i, 8);
                if (skyLight(light + i + 8) > skyLight(&out[i + 8])) std::memcpy(&out[i + 8], light + i + 8, 8);
            }
    }
    return out.empty() ? tile.whole : out;
}

// One mip level of a tile: from the texture into `old` when that is not 0, then `light` into the texture. A row is 4 texels high in a page.
bool exchange(IDirect3DTexture9* texture, int level, const RECT& place, int rows, int rowBytes, unsigned char* old, const unsigned char* light)
{
    D3DLOCKED_RECT locked;
    if (FAILED(texture->LockRect(static_cast<UINT>(level), &locked, &place, 0))) return false;
    for (int r = 0; r < rows; ++r)
    {
        unsigned char* const row = static_cast<unsigned char*>(locked.pBits) + static_cast<std::ptrdiff_t>(r) * locked.Pitch;
        if (old) std::memcpy(old + r * rowBytes, row, static_cast<std::size_t>(rowBytes));
        if (light) std::memcpy(row, light + r * rowBytes, static_cast<std::size_t>(rowBytes));
    }
    texture->UnlockRect(static_cast<UINT>(level));
    return true;
}

// False = the texture is not there (yet).
bool writePage(Tile& tile)
{
    IDirect3DTexture9* const texture = static_cast<IDirect3DTexture9*>(g_breaks.pages[tile.page]->baseTexture);
    D3DSURFACE_DESC top;
    if (!texture || FAILED(texture->GetLevelDesc(0, &top))) return false;
    int left = 0;                       // mip levels that the texture quality left out
    while (left < kMips && (static_cast<int>(top.Width) << left) < kPageWidth) ++left;
    const D3DFORMAT blocks = g_breaks.newBlocks ? static_cast<D3DFORMAT>(bf2blocks::BC7) : D3DFMT_DXT5;      // tiles in the other format do not fit into the page
    if (top.Format != blocks || left == kMips || (static_cast<int>(top.Width) << left) != kPageWidth || tile.x + kSide > kPageWidth || tile.y + kSide > (static_cast<int>(top.Height) << left)) return true;     // can never fit

    const bool first = tile.whole.empty();
    std::vector<unsigned char> whole(first ? kPageBytes : 0), light;
    for (int pass = first ? 0 : 1; pass < 2; ++pass)      // 0 = keep the old light, 1 = write
    {
        if (pass == 1) light = lightOf(tile);
        int at = 0;
        for (int mip = 0; mip < kMips; ++mip)
        {
            const int side = kSide >> mip, blocks = side / 4, bytes = blocks * blocks * 16, level = mip - left;
            if (level >= 0 && level < static_cast<int>(texture->GetLevelCount()))
            {
                const RECT place = { tile.x >> mip, tile.y >> mip, (tile.x >> mip) + side, (tile.y >> mip) + side };
                if (!exchange(texture, level, place, blocks, blocks * 16, pass == 0 ? &whole[at] : 0, pass == 0 ? 0 : &light[at])) return false;
            }
            at += bytes;
        }
        if (pass == 0) tile.whole.swap(whole);
    }
    return true;
}

// The next mip level of a ground tile in the same memory, as readGroundShadow makes it.
void halve(std::vector<unsigned char>& light, int side)
{
    for (int z = 0; z < side / 2; ++z)
        for (int x = 0; x < side / 2; ++x)
        {
            const unsigned char* const from = &light[static_cast<std::size_t>(2 * z * side + 2 * x)];
            light[static_cast<std::size_t>(z * (side / 2) + x)] = static_cast<unsigned char>((from[0] + from[1] + from[side] + from[side + 1] + 2) / 4);
        }
}

// left = mip levels of the file that are not in the texture (openbf2.gfx.enhanced.lightMapDetail)
bool writeGround(Tile& tile, IDirect3DTexture9* texture, int left)
{
    const int top0 = kSide >> left, atX = tile.x >> left, atY = tile.y >> left;
    D3DSURFACE_DESC top;
    if (FAILED(texture->GetLevelDesc(0, &top))) return false;
    if (top.Format != D3DFMT_A8 || atX + top0 > static_cast<int>(top.Width) || atY + top0 > static_cast<int>(top.Height)) return true;       // made for a map of another size
    if (tile.whole.empty())
    {
        std::vector<unsigned char> whole(static_cast<std::size_t>(top0) * top0);
        const RECT place = { atX, atY, atX + top0, atY + top0 };
        if (!exchange(texture, 0, place, top0, top0, whole.data(), 0)) return false;
        tile.whole.swap(whole);
    }
    std::vector<unsigned char> light = lightOf(tile);
    if (light.size() == static_cast<std::size_t>(kGroundBytes))         // from the file. The light of the whole things comes from the texture and has its size already
        for (int i = 0; i < left; ++i) halve(light, kSide >> i);
    for (int level = 0, side = top0; side > 0 && level < static_cast<int>(texture->GetLevelCount()); ++level, side /= 2)
    {
        const RECT place = { atX >> level, atY >> level, (atX >> level) + side, (atY >> level) + side };
        if (!exchange(texture, level, place, side, side, 0, light.data())) return false;
        halve(light, side);
    }
    return true;
}

void putOff(int index)
{
    Tile& tile = g_breaks.tiles[index];
    if (tile.waits) return;
    tile.waits = true;
    g_breaks.waiting.push_back(index);
}

} // namespace

void enhancedBreakLevel(const std::string& level, const std::string& file, const EnhancedBreakNames& names, dx9rend::EngineTexture* const* pages, int pageCount)
{
    std::lock_guard<std::mutex> lock(g_breaks.mutex);
    forget();
    if (names.empty()) return;
    g_breaks.pages.assign(pages, pages + pageCount);
    const char* const fault = readBreaks(file);
    ::renddx9abi::logf("[enhanced light] light round destroyed objects of %s: %s, %u object(s), %u tile(s)", level.c_str(), fault ? fault : "read", static_cast<unsigned int>(names.size()),
                       static_cast<unsigned int>(g_breaks.tiles.size()));
    if (fault)
    {
        forget();
        return;
    }
    g_breaks.level = level;
    g_breaks.names = names;
    g_breaks.changed = true;            // things that were destroyed before the files were read
}

void enhancedBreakClear()
{
    std::lock_guard<std::mutex> lock(g_breaks.mutex);
    forget();
}

void enhancedBreakNewLevel()
{
    std::lock_guard<std::mutex> lock(g_breaks.mutex);
    g_breaks.stateLevel.clear();
    g_breaks.broken.clear();
    g_breaks.changed = true;            // tiles that are still changed go back
}

void enhancedBreakState(const std::string& objectName)
{
    if (!::bf2gfx11::active()) return;                                      // also with objectLight 0: the switch can be on again later
    const std::size_t key = objectName.find('=');
    const std::size_t place = key == std::string::npos ? key : objectName.find('=', key + 1);
    if (place == std::string::npos) return;
    const bool wreck = place - key > 2 && objectName[place - 2] != '0';     // "=1K=" and up, K = level of detail
    std::string name = objectName.substr(0, key) + objectName.substr(place);
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::string level = enhancedLevelName();

    std::lock_guard<std::mutex> lock(g_breaks.mutex);
    if (g_breaks.stateLevel != level)
    {
        g_breaks.stateLevel = level;
        g_breaks.broken.clear();
        g_breaks.changed = true;
    }
    if (wreck ? g_breaks.broken.insert(name).second : g_breaks.broken.erase(name) != 0) g_breaks.changed = true;
}

void enhancedBreakUpdate(dx9rend::EngineTexture* ground, unsigned int groundSerial, int groundSkip)
{
    std::lock_guard<std::mutex> lock(g_breaks.mutex);
    if (g_breaks.tiles.empty()) return;
    IDirect3DTexture9* const groundTexture = ground ? static_cast<IDirect3DTexture9*>(ground->baseTexture) : 0;

    if (groundTexture && g_breaks.groundSerial != groundSerial)         // read anew: everything is whole in it
    {
        g_breaks.groundSerial = groundSerial;
        for (Tile& tile : g_breaks.tiles) if (tile.kind == KindGround) tile.whole.clear();
        for (const int object : g_breaks.shown)
            for (const int index : g_breaks.tilesOf[object]) if (g_breaks.tiles[index].kind == KindGround) putOff(index);
    }
    if (g_breaks.changed)
    {
        g_breaks.changed = false;
        std::set<int> now;
        if (g_breaks.stateLevel == g_breaks.level)
            for (const std::string& name : g_breaks.broken)
            {
                const EnhancedBreakNames::const_iterator found = g_breaks.names.find(name);
                if (found != g_breaks.names.end()) now.insert(found->second.begin(), found->second.end());
            }
        std::vector<int> other;
        std::set_symmetric_difference(now.begin(), now.end(), g_breaks.shown.begin(), g_breaks.shown.end(), std::back_inserter(other));
        for (const int object : other) for (const int index : g_breaks.tilesOf[object]) putOff(index);
        g_breaks.shown.swap(now);
        if (!other.empty()) ::renddx9abi::logf("[enhanced light] %u object(s) are destroyed, %u tile(s) of the light change", static_cast<unsigned int>(g_breaks.shown.size()), static_cast<unsigned int>(g_breaks.waiting.size()));
    }
    if (g_breaks.waiting.empty()) return;

    std::vector<int> still;
    unsigned int written = 0;
    for (const int index : g_breaks.waiting)
    {
        Tile& tile = g_breaks.tiles[index];
        const bool can = written < kTilesPerView && (tile.kind == KindPage || groundTexture);
        if (can && (tile.kind == KindPage ? writePage(tile) : writeGround(tile, groundTexture, groundSkip)))
        {
            tile.waits = false;
            ++written;
        }
        else still.push_back(index);
    }
    g_breaks.waiting.swap(still);
}

} } }
#endif
