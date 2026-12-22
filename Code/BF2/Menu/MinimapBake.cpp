// [CHOSEN, not recovered] OpenBF2 mod: auto-baked top-down minimap. See MinimapBake.h.
#include "MinimapBake.h"
#if !DEDICATED
#include "BF2HudManager.h"
#include "Bf2MenuMapNode.h"
#include "../Core/ClassManager.h"
#include "../Core/SettingsRepostitory.h"
#include "../External/BFMeme/System.h"
#include "../Game/IGame.h"
#include "../IO/Console/Console.h"
#include "../IO/File/FileManager.h"
#include "../Physics/HeightmapCluster.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#ifdef _WIN32
#  include <direct.h>
#else
#  include <sys/stat.h>
#  include <sys/types.h>
#endif

namespace dice { namespace hfe {
extern ClassManager* classManager;
extern hud::BF2HudManager* hudManager;
namespace hud {
namespace minimap_bake {

namespace {

// The retail capture command renders into a hard 2048 x 2048 target (RendDX9 0x1002C5F0).
const int kTileSide = 2048;
// Bumped when the file layout or the bake changes, so old cache files are not reused.
const int kCacheVersion = 1;

struct State
{
    int enabled;
    int size;
    int cache;
    int height;
    int log;
    int generation;              // grows with each rebake; names the file the engine loads
    bool forceRebake;
    std::string bakedKey;        // map + size + world size of the last bake or cache check this session
    std::string failedKey;       // a key whose bake failed; not retried until rebake or a setting change
    State() : enabled(0), size(kDefaultSize), cache(1), height(0), log(0), generation(0),
              forceRebake(false) {}
};

State& state()
{
    static State s;
    return s;
}

void logf(const char* format, ...)
{
    if (!state().log)
        return;
    char buffer[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    buffer[sizeof(buffer) - 1] = 0;
    if (io::mainConsole)
        io::mainConsole->output(std::string("minimapBake: ") + buffer);
    // [TEMP] own log file, one line per message, removed from the finished branch.
    if (std::FILE* f = std::fopen("openbf2.minimapbake.log", "a")) {
        std::fprintf(f, "%s\n", buffer);
        std::fclose(f);
    }
}

std::string runConsole(const std::string& line)
{
    std::string out;
    if (io::mainConsole)
        io::mainConsole->executeLine(line, out, false, true, false, false, false);
    return out;
}

std::string trim(const std::string& s)
{
    std::string::size_type a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// Reads a 0/1 console property. False when the answer is not recognisable.
bool readSwitch(const char* command, bool& value)
{
    const std::string answer = trim(runConsole(command));
    if (answer.empty())
        return false;
    if (answer[0] == '1' || answer.compare(0, 4, "true") == 0) { value = true; return true; }
    if (answer[0] == '0' || answer.compare(0, 5, "false") == 0) { value = false; return true; }
    return false;
}

std::string sanitize(const std::string& map)
{
    std::string out;
    for (std::string::size_type i = 0; i < map.size(); ++i) {
        const char c = map[i];
        out += (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') ? c : '_';
    }
    return out;
}

std::string forwardSlashes(std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

void makeDirectories(const std::string& filePath)
{
    const std::string path = forwardSlashes(filePath);
    for (std::string::size_type i = 1; i < path.size(); ++i) {
        if (path[i] != '/')
            continue;
        const std::string part = path.substr(0, i);
        if (part.size() == 2 && part[1] == ':')
            continue;
#ifdef _WIN32
        _mkdir(part.c_str());
#else
        mkdir(part.c_str(), 0755);
#endif
    }
}

// Engine-relative name of the file the HUD loads, and where that name is written to.
std::string engineName(const std::string& map, int size, int generation)
{
    char tail[64];
    if (generation > 0)
        std::snprintf(tail, sizeof(tail), "_%d_g%d.dds", size, generation);
    else
        std::snprintf(tail, sizeof(tail), "_%d.dds", size);
    return "OpenBF2Cache/Minimap/" + sanitize(map) + tail;
}

std::string writePathFor(const std::string& name)
{
    std::string out;
    if (io::fileManager)
        io::fileManager->getWritePath(name, out);
    return forwardSlashes(out);
}

bool readFile(const std::string& path, std::vector<std::uint8_t>& data)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f)
        return false;
    std::fseek(f, 0, SEEK_END);
    const long length = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    bool ok = length > 0;
    if (ok) {
        data.resize(static_cast<std::size_t>(length));
        ok = std::fread(&data[0], 1, data.size(), f) == data.size();
    }
    std::fclose(f);
    return ok;
}

bool writeFile(const std::string& path, const void* data, std::size_t length)
{
    makeDirectories(path);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f)
        return false;
    const bool ok = std::fwrite(data, 1, length, f) == length;
    std::fclose(f);
    return ok;
}

std::string keyText(const std::string& map, int size, int world)
{
    char text[256];
    std::snprintf(text, sizeof(text), "minimapbake v%d map=%s size=%d world=%d\n", kCacheVersion,
                  sanitize(map).c_str(), size, world);
    return text;
}

bool cacheIsFresh(const std::string& map, int size, int world)
{
    std::vector<std::uint8_t> sidecar;
    if (!readFile(writePathFor(engineName(map, size, 0)) + ".key", sidecar))
        return false;
    const std::string expected = keyText(map, size, world);
    if (std::string(sidecar.begin(), sidecar.end()) != expected)
        return false;
    std::FILE* f = std::fopen(writePathFor(engineName(map, size, 0)).c_str(), "rb");
    if (!f)
        return false;
    std::fclose(f);
    return true;
}

// Highest terrain height on a coarse grid over the square world. Zero when the terrain is missing.
float highestTerrain(int worldSize)
{
    if (!classManager)
        return 0.0f;
    world::IHeightmapCluster* const terrain = static_cast<world::IHeightmapCluster*>(
        classManager->getSingleton(std::string("HeightmapCluster")));
    if (!terrain)
        return 0.0f;
    const int steps = 48;
    float highest = -1.0e9f;
    for (int iz = 0; iz <= steps; ++iz) {
        for (int ix = 0; ix <= steps; ++ix) {
            const float x = (static_cast<float>(ix) / steps - 0.5f) * worldSize;
            const float z = (static_cast<float>(iz) / steps - 0.5f) * worldSize;
            highest = std::max(highest, static_cast<float>(terrain->getHeightInWorldCoords(x, z)));
        }
    }
    return highest > -1.0e8f ? highest : 0.0f;
}

// Reads the 32-bit DDS the retail capture command writes (uncompressed A8R8G8B8, top row first).
bool readCapture(const std::string& path, int side, std::vector<std::uint8_t>& bgra)
{
    std::vector<std::uint8_t> file;
    if (!readFile(path, file) || file.size() < 128)
        return false;
    const auto word = [&file](std::size_t at) {
        return static_cast<std::uint32_t>(file[at]) | (static_cast<std::uint32_t>(file[at + 1]) << 8)
             | (static_cast<std::uint32_t>(file[at + 2]) << 16) | (static_cast<std::uint32_t>(file[at + 3]) << 24);
    };
    if (word(0) != 0x20534444u || word(4) != 124u)
        return false;
    if (static_cast<int>(word(12)) != side || static_cast<int>(word(16)) != side)
        return false;
    if (word(88) != 32u)
        return false;
    const std::size_t bytes = static_cast<std::size_t>(side) * side * 4;
    if (file.size() < 128 + bytes)
        return false;
    bgra.assign(file.begin() + 128, file.begin() + 128 + bytes);
    return true;
}

// Runs renderer.makeTopWorldScreen for one square. Answers false (with `why`) when no usable file appears.
bool captureTile(const std::string& basePath, float centreX, float height, float centreZ, float extent,
                 std::vector<std::uint8_t>& bgra, std::string& why)
{
    std::remove((basePath + ".dds").c_str());
    char position[96];
    std::snprintf(position, sizeof(position), "%.3f/%.3f/%.3f", centreX, height, centreZ);
    char extentText[32];
    std::snprintf(extentText, sizeof(extentText), "%.3f", extent);
    const std::string quoted = basePath.find(' ') == std::string::npos ? basePath : "\"" + basePath + "\"";
    const std::string line = "renderer.makeTopWorldScreen " + std::to_string(kTileSide) + " " + quoted + " "
                             + position + " " + extentText;
    const std::string answer = runConsole(line);
    logf("capture %s -> '%s'", line.c_str(), answer.c_str());
    if (!readCapture(basePath + ".dds", kTileSide, bgra)) {
        why = "the capture wrote no readable " + basePath + ".dds (command answered '" + trim(answer) + "')";
        return false;
    }
    std::remove((basePath + ".dds").c_str());
    return true;
}

// Halves a BGRA image with a 2 x 2 box filter.
void halve(const std::vector<std::uint8_t>& src, int width, int height, std::vector<std::uint8_t>& dst)
{
    const int outWidth = std::max(1, width / 2), outHeight = std::max(1, height / 2);
    dst.resize(static_cast<std::size_t>(outWidth) * outHeight * 4);
    for (int y = 0; y < outHeight; ++y) {
        for (int x = 0; x < outWidth; ++x) {
            const int x0 = std::min(x * 2, width - 1), x1 = std::min(x * 2 + 1, width - 1);
            const int y0 = std::min(y * 2, height - 1), y1 = std::min(y * 2 + 1, height - 1);
            for (int c = 0; c < 4; ++c) {
                const unsigned sum = src[(static_cast<std::size_t>(y0) * width + x0) * 4 + c]
                                   + src[(static_cast<std::size_t>(y0) * width + x1) * 4 + c]
                                   + src[(static_cast<std::size_t>(y1) * width + x0) * 4 + c]
                                   + src[(static_cast<std::size_t>(y1) * width + x1) * 4 + c];
                dst[(static_cast<std::size_t>(y) * outWidth + x) * 4 + c] = static_cast<std::uint8_t>((sum + 2) / 4);
            }
        }
    }
}

std::uint16_t pack565(int r, int g, int b)
{
    return static_cast<std::uint16_t>(((r * 31 + 127) / 255) << 11 | ((g * 63 + 127) / 255) << 5 | ((b * 31 + 127) / 255));
}

void unpack565(std::uint16_t c, int& r, int& g, int& b)
{
    r = (c >> 11) & 31; g = (c >> 5) & 63; b = c & 31;
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
}

// Bounding-box DXT1 encoder (four-colour mode). The image is opaque; alpha is ignored.
void encodeDxt1(const std::vector<std::uint8_t>& bgra, int width, int height, std::vector<std::uint8_t>& out)
{
    const int blocksX = std::max(1, (width + 3) / 4), blocksY = std::max(1, (height + 3) / 4);
    for (int by = 0; by < blocksY; ++by) {
        for (int bx = 0; bx < blocksX; ++bx) {
            int px[16][3];
            int lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
            for (int i = 0; i < 16; ++i) {
                const int x = std::min(bx * 4 + (i & 3), width - 1);
                const int y = std::min(by * 4 + (i >> 2), height - 1);
                const std::uint8_t* p = &bgra[(static_cast<std::size_t>(y) * width + x) * 4];
                px[i][0] = p[2]; px[i][1] = p[1]; px[i][2] = p[0];   // r, g, b
                for (int c = 0; c < 3; ++c) { lo[c] = std::min(lo[c], px[i][c]); hi[c] = std::max(hi[c], px[i][c]); }
            }
            for (int c = 0; c < 3; ++c) {                      // pull the box in a little: better fit on average
                const int inset = (hi[c] - lo[c]) / 16;
                lo[c] += inset; hi[c] -= inset;
            }
            std::uint16_t c0 = pack565(hi[0], hi[1], hi[2]);
            std::uint16_t c1 = pack565(lo[0], lo[1], lo[2]);
            std::uint32_t indices = 0;
            if (c0 != c1) {
                if (c0 < c1) std::swap(c0, c1);                // c0 > c1 selects the four-colour mode
                int pal[4][3];
                unpack565(c0, pal[0][0], pal[0][1], pal[0][2]);
                unpack565(c1, pal[1][0], pal[1][1], pal[1][2]);
                for (int c = 0; c < 3; ++c) {
                    pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
                    pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
                }
                for (int i = 0; i < 16; ++i) {
                    int best = 0, bestDistance = 1 << 30;
                    for (int k = 0; k < 4; ++k) {
                        const int dr = px[i][0] - pal[k][0], dg = px[i][1] - pal[k][1], db = px[i][2] - pal[k][2];
                        const int d = dr * dr + dg * dg + db * db;
                        if (d < bestDistance) { bestDistance = d; best = k; }
                    }
                    indices |= static_cast<std::uint32_t>(best) << (2 * i);
                }
            }
            const std::uint8_t block[8] = {
                static_cast<std::uint8_t>(c0), static_cast<std::uint8_t>(c0 >> 8),
                static_cast<std::uint8_t>(c1), static_cast<std::uint8_t>(c1 >> 8),
                static_cast<std::uint8_t>(indices), static_cast<std::uint8_t>(indices >> 8),
                static_cast<std::uint8_t>(indices >> 16), static_cast<std::uint8_t>(indices >> 24) };
            out.insert(out.end(), block, block + 8);
        }
    }
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

// DXT1 DDS with the full mip chain, built from a square BGRA image.
void buildDds(std::vector<std::uint8_t> image, int side, std::vector<std::uint8_t>& dds)
{
    int levels = 1;
    for (int s = side; s > 1; s >>= 1) ++levels;
    dds.clear();
    put32(dds, 0x20534444u); put32(dds, 124u);
    put32(dds, 0x1u | 0x2u | 0x4u | 0x1000u | 0x20000u | 0x80000u);   // caps, height, width, pixelformat, mips, linear size
    put32(dds, side); put32(dds, side);
    put32(dds, static_cast<std::uint32_t>(std::max(1, side / 4)) * std::max(1, side / 4) * 8);
    put32(dds, 0u); put32(dds, levels);
    for (int i = 0; i < 11; ++i) put32(dds, 0u);
    put32(dds, 32u); put32(dds, 0x4u); put32(dds, 0x31545844u);       // pixel format: FourCC 'DXT1'
    for (int i = 0; i < 5; ++i) put32(dds, 0u);
    put32(dds, 0x401008u); put32(dds, 0u); put32(dds, 0u); put32(dds, 0u); put32(dds, 0u);
    std::vector<std::uint8_t> next;
    int width = side;
    for (int level = 0; level < levels; ++level) {
        encodeDxt1(image, width, width, dds);
        if (level + 1 < levels) {
            halve(image, width, width, next);
            image.swap(next);
            width = std::max(1, width / 2);
        }
    }
}

// Renders the whole level and writes the DXT1 file. Answers false (with `why`) on failure.
bool bake(const std::string& map, int size, int world, int generation, std::string& why)
{
    State& s = state();
    float cameraHeight = static_cast<float>(s.height);
    if (cameraHeight <= 0.0f)
        cameraHeight = std::max(100.0f, highestTerrain(world) + 50.0f);
    const std::string tileBase = writePathFor("OpenBF2Cache/Minimap/" + sanitize(map) + "_tile");

    // The capture reads the live renderer toggles. Shadow updates are switched off (the shadow pass hands the
    // window-sized depth surface back mid-frame and a 2048 capture would keep only the window's rows) and the
    // sky dome is hidden, then both are put back.
    bool shadows = true, sky = true;
    const bool haveShadows = readSwitch("lightManager.shadowUpdatesEnabled", shadows);
    const bool haveSky = readSwitch("renderer.drawSkyDome", sky);
    if (haveShadows && shadows) runConsole("lightManager.shadowUpdatesEnabled 0");
    if (haveSky && sky) runConsole("renderer.drawSkyDome 0");

    std::vector<std::uint8_t> tile, image;
    bool ok = true;
    const float w = static_cast<float>(world);
    if (size >= 4096) {
        image.assign(static_cast<std::size_t>(size) * size * 4, 0);
        for (int j = 0; j < 2 && ok; ++j) {              // j = 0 is the north row (+z is up in the image)
            for (int i = 0; i < 2 && ok; ++i) {          // i = 0 is the west column
                const float centreX = (static_cast<float>(i) - 0.5f) * w * 0.5f;
                const float centreZ = (0.5f - static_cast<float>(j)) * w * 0.5f;
                ok = captureTile(tileBase, centreX, cameraHeight, centreZ, w * 0.5f, tile, why);
                if (!ok) break;
                for (int row = 0; row < kTileSide; ++row) {
                    std::memcpy(&image[(static_cast<std::size_t>(j * kTileSide + row) * size + i * kTileSide) * 4],
                                &tile[static_cast<std::size_t>(row) * kTileSide * 4],
                                static_cast<std::size_t>(kTileSide) * 4);
                }
            }
        }
    } else {
        ok = captureTile(tileBase, 0.0f, cameraHeight, 0.0f, w, image, why);
        if (ok && size < kTileSide) {
            halve(image, kTileSide, kTileSide, tile);
            image.swap(tile);
        }
    }

    if (haveSky && sky) runConsole("renderer.drawSkyDome 1");
    if (haveShadows && shadows) runConsole("lightManager.shadowUpdatesEnabled 1");
    if (!ok)
        return false;

    std::vector<std::uint8_t> dds;
    buildDds(image, size, dds);
    std::vector<std::uint8_t>().swap(image);
    const std::string primary = writePathFor(engineName(map, size, generation));
    if (!writeFile(primary, &dds[0], dds.size())) {
        why = "could not write " + primary;
        return false;
    }
    if (generation > 0) {                                // keep the generation-0 file as the cache of later sessions
        const std::string cached = writePathFor(engineName(map, size, 0));
        if (!writeFile(cached, &dds[0], dds.size())) {
            why = "could not write " + cached;
            return false;
        }
    }
    const std::string key = keyText(map, size, world);
    writeFile(writePathFor(engineName(map, size, 0)) + ".key", key.data(), key.size());
    logf("baked %s (%d x %d, %u bytes, camera height %.1f m)", primary.c_str(), size, size,
         static_cast<unsigned>(dds.size()), cameraHeight);
    return true;
}

int clampSize(int value)
{
    if (value <= 1024) return 1024;
    if (value <= 2048) return 2048;
    return 4096;
}

} // namespace

int enabled() { return state().enabled; }
void setEnabled(int value) { state().enabled = value != 0 ? 1 : 0; state().failedKey.clear(); }
int size() { return state().size; }
void setSize(int value) { state().size = clampSize(value); state().failedKey.clear(); }
int cache() { return state().cache; }
void setCache(int value) { state().cache = value != 0 ? 1 : 0; }
int height() { return state().height; }
void setHeight(int value) { state().height = value < 0 ? 0 : (value > 900 ? 900 : value); }
int logEnabled() { return state().log; }
void setLogEnabled(int value) { state().log = value != 0 ? 1 : 0; }

// Befriended by the map node (Bf2MenuMapNode.h): setMinimapTexture is private there.
void rebindMapTexture(meme::Bf2MenuMapNode* node, const std::string& name)
{
    node->setMinimapTexture(name);
}

int rebakeRequested() { return 0; }

void setRebakeRequested(int value)
{
    if (!value)
        return;
    State& s = state();
    s.forceRebake = true;
    s.failedKey.clear();
    ++s.generation;
    if (!s.enabled) {
        logf("rebake requested but openbf2.hud.minimapBake is 0");
        return;
    }
    // Rebind the map node; its setMinimapTexture runs the hook, which sees forceRebake.
    if (game && hudManager && hudManager->getMap()) {
        const std::string name = "Levels/" + game->getCurrentMapName() + "/Hud/Minimap/ingameMap.tga";
        rebindMapTexture(hudManager->getMap(), name);
    }
}

int textureFor(meme::System* system, int retailHandle)
{
    State& s = state();
    if (!s.enabled || !system || !game)
        return retailHandle;
    const std::string map = game->getCurrentMapName();
    if (map.empty())
        return retailHandle;
    const int sizeNow = clampSize(s.size);
    const int worldNow = settings ? settings->intGet(std::string("GLSWorldSizeX"), 0) : 0;
    if (worldNow <= 0) {
        logf("GLSWorldSizeX is %d, the level is not ready; keeping the shipped map", worldNow);
        return retailHandle;
    }
    char keyBuffer[256];
    std::snprintf(keyBuffer, sizeof(keyBuffer), "%s|%d|%d|%d", map.c_str(), sizeNow, worldNow, s.height);
    const std::string key = keyBuffer;
    if (!s.forceRebake && s.failedKey == key)
        return retailHandle;

    const bool fresh = !s.forceRebake && ((s.cache && cacheIsFresh(map, sizeNow, worldNow)) || s.bakedKey == key);
    int generation = 0;
    if (s.forceRebake)
        generation = s.generation;
    else if (s.bakedKey == key)
        generation = s.generation;                       // the file the last rebake of this map made
    if (!fresh) {
        std::string why;
        logf("baking %s at %d (world %d m)", map.c_str(), sizeNow, worldNow);
        if (!bake(map, sizeNow, worldNow, generation, why)) {
            s.failedKey = key;
            s.forceRebake = false;
            logf("bake failed: %s; keeping the shipped map", why.c_str());
            return retailHandle;
        }
    }
    s.forceRebake = false;
    s.bakedKey = key;
    const std::string name = engineName(map, sizeNow, generation);
    const int handle = system->loadTexture(name.c_str(), false);
    if (!handle) {
        s.failedKey = key;
        logf("the engine could not load %s; keeping the shipped map", name.c_str());
        return retailHandle;
    }
    logf("showing %s (%.0f x %.0f)", name.c_str(), system->getTextureWidth(handle), system->getTextureHeight(handle));
    return handle;
}

} // namespace minimap_bake
} } }
#endif
