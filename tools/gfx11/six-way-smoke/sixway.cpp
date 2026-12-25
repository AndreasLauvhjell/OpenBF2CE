// Light pictures from six sides for smoke. Own code, no libraries, one file.
//
//   sixway <picture.dds> [options]
//
// Reads a smoke picture of the game or a mod and writes <picture>_6a.dds and <picture>_6b.dds beside it (or in the folder of
// -o). The opacity of the picture is not changed: the tool builds a cloud that is as dense in each pixel as the picture says, and
// follows light through it. What the channels mean is written in README.md.
//
//   -frames X Y     the picture is a book with X times Y frames, each is a cloud of its own (default 1 1)
//   -size N         pixels of one frame in the light pictures (default: as in the picture, at most 256)
//   -paths N        light paths for each pixel (default 384). More = less grain
//   -depth D        optical depth through the thickest part (default 6). More = more shade between the lumps
//   -bump B         how much the painted light of the picture shapes the front of the cloud, 0 to 1 (default 0.5)
//   -threads N      processor threads (default: all). Fewer keep the computer cool and free for other work
//   -o FOLDER       where the results go
//   -preview FILE   also writes a .ppm: the opacity, the six pictures, and the smoke in the sun from four sides
//
// Build: cl /O2 /EHsc /std:c++14 sixway.cpp      or      g++ -O3 -std=c++14 -pthread sixway.cpp -o sixway
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

typedef std::vector<float> Plane;

struct Picture { int width = 0, height = 0; std::vector<float> rgba; };

struct Random
{
    uint64_t state;
    explicit Random(uint64_t seed) : state(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) { next(); next(); }
    uint32_t next()
    {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        const uint32_t x = static_cast<uint32_t>(((state >> 18) ^ state) >> 27), r = static_cast<uint32_t>(state >> 59);
        return (x >> r) | (x << ((32 - r) & 31));
    }
    float unit() { return (next() >> 8) * (1.0f / 16777216.0f); }
};

// ---------------------------------------------------------------------------------------------------------------- pictures

uint32_t word(const uint8_t* at) { return at[0] | at[1] << 8 | at[2] << 16 | static_cast<uint32_t>(at[3]) << 24; }

bool readFile(const std::string& name, std::vector<uint8_t>& bytes)
{
    FILE* const f = std::fopen(name.c_str(), "rb");
    if (!f) return false;
    uint8_t part[65536];
    for (size_t n; (n = std::fread(part, 1, sizeof part, f)) > 0;) bytes.insert(bytes.end(), part, part + n);
    std::fclose(f);
    return true;
}

void unpack565(unsigned c, float* rgb)
{
    rgb[0] = (c >> 11 & 31) / 31.0f; rgb[1] = (c >> 5 & 63) / 63.0f; rgb[2] = (c & 31) / 31.0f;
}

// DXT1, DXT3, DXT5 and pictures with 24 or 32 bits. Only the largest size.
bool readDds(const std::string& name, Picture& out, std::string& error)
{
    std::vector<uint8_t> b;
    if (!readFile(name, b)) { error = "cannot be read"; return false; }
    if (b.size() < 128 || std::memcmp(b.data(), "DDS ", 4)) { error = "is no DDS file"; return false; }
    const int w = static_cast<int>(word(&b[16])), h = static_cast<int>(word(&b[12]));
    if (w < 1 || h < 1 || w > 16384 || h > 16384) { error = "has a wrong size"; return false; }
    out.width = w; out.height = h;
    out.rgba.assign(static_cast<size_t>(w) * h * 4, 1.0f);
    const uint32_t kind = word(&b[84]);
    const uint8_t* const data = b.data() + 128;
    const size_t room = b.size() - 128;
    if (word(&b[80]) & 4) {
        const int version = kind == 0x31545844 ? 1 : kind == 0x33545844 ? 3 : kind == 0x35545844 ? 5 : 0;
        if (!version) { error = "has a compression that is not DXT1, DXT3 or DXT5"; return false; }
        const size_t block = version == 1 ? 8 : 16;
        if (room < static_cast<size_t>((w + 3) / 4) * ((h + 3) / 4) * block) { error = "is too short"; return false; }
        for (int by = 0; by < (h + 3) / 4; ++by) for (int bx = 0; bx < (w + 3) / 4; ++bx) {
            const uint8_t* const p = data + (static_cast<size_t>(by) * ((w + 3) / 4) + bx) * block;
            const uint8_t* const c = version == 1 ? p : p + 8;
            const unsigned c0 = c[0] | c[1] << 8, c1 = c[2] | c[3] << 8;
            float colour[4][4];
            unpack565(c0, colour[0]); unpack565(c1, colour[1]);
            const bool four = version != 1 || c0 > c1;
            for (int k = 0; k < 3; ++k) {
                colour[2][k] = four ? (2 * colour[0][k] + colour[1][k]) / 3 : (colour[0][k] + colour[1][k]) / 2;
                colour[3][k] = four ? (colour[0][k] + 2 * colour[1][k]) / 3 : 0.0f;
            }
            colour[0][3] = colour[1][3] = colour[2][3] = 1.0f; colour[3][3] = four ? 1.0f : 0.0f;
            float alpha[8];
            uint64_t index = 0;
            if (version == 5) {
                alpha[0] = p[0] / 255.0f; alpha[1] = p[1] / 255.0f;
                for (int k = 1; k < 7; ++k) alpha[k + 1] = p[0] > p[1] ? ((7 - k) * alpha[0] + k * alpha[1]) / 7 : k < 5 ? ((5 - k) * alpha[0] + k * alpha[1]) / 5 : k == 5 ? 0.0f : 1.0f;
                for (int k = 0; k < 6; ++k) index |= static_cast<uint64_t>(p[2 + k]) << (8 * k);
            }
            const uint32_t which = word(c + 4);
            for (int i = 0; i < 16; ++i) {
                const int x = bx * 4 + i % 4, y = by * 4 + i / 4;
                if (x >= w || y >= h) continue;
                float* const o = &out.rgba[(static_cast<size_t>(y) * w + x) * 4];
                std::memcpy(o, colour[which >> (2 * i) & 3], sizeof colour[0]);
                if (version == 3) o[3] = (p[i / 2] >> (i % 2 * 4) & 15) / 15.0f;
                if (version == 5) o[3] = alpha[index >> (3 * i) & 7];
            }
        }
        return true;
    }
    const unsigned bits = word(&b[88]);
    if (bits != 24 && bits != 32) { error = "has neither 24 nor 32 bits for a pixel"; return false; }
    if (room < static_cast<size_t>(w) * h * bits / 8) { error = "is too short"; return false; }
    const uint32_t mask[4] = { word(&b[92]), word(&b[96]), word(&b[100]), (word(&b[80]) & 1) ? word(&b[104]) : 0 };
    for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) {
        uint32_t v = 0;
        std::memcpy(&v, data + i * bits / 8, bits / 8);
        for (int k = 0; k < 4; ++k) if (mask[k]) out.rgba[i * 4 + k] = static_cast<float>(static_cast<double>(v & mask[k]) / mask[k]);
    }
    return true;
}

// A8R8G8B8 with all mips. `rgba` 0..1.
bool writeDds(const std::string& name, int w, int h, const std::vector<float>& rgba)
{
    int mips = 1;
    while ((std::max)(w, h) >> mips) ++mips;
    uint8_t head[128] = {};
    const auto put = [&](int at, uint32_t v) { for (int k = 0; k < 4; ++k) head[at + k] = static_cast<uint8_t>(v >> (8 * k)); };
    std::memcpy(head, "DDS ", 4);
    put(4, 124); put(8, 0x2100F); put(12, h); put(16, w); put(20, w * 4); put(28, mips);
    put(76, 32); put(80, 0x41); put(88, 32); put(92, 0xFF0000); put(96, 0xFF00); put(100, 0xFF); put(104, 0xFF000000u);
    put(108, 0x401008);
    FILE* const f = std::fopen(name.c_str(), "wb");
    if (!f) return false;
    bool good = std::fwrite(head, 1, sizeof head, f) == sizeof head;
    std::vector<float> now = rgba;
    for (int level = 0; level < mips; ++level) {
        std::vector<uint8_t> bytes(now.size());
        for (size_t i = 0; i < now.size(); i += 4) for (int k = 0; k < 4; ++k)
            bytes[i + (k < 3 ? 2 - k : 3)] = static_cast<uint8_t>((std::min)((std::max)(now[i + k], 0.0f), 1.0f) * 255.0f + 0.5f);
        good = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() && good;
        const int nw = (std::max)(w / 2, 1), nh = (std::max)(h / 2, 1);
        std::vector<float> next(static_cast<size_t>(nw) * nh * 4);
        for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x) for (int k = 0; k < 4; ++k) {
            const int x1 = (std::min)(2 * x + 1, w - 1), y1 = (std::min)(2 * y + 1, h - 1), x0 = (std::min)(2 * x, w - 1), y0 = (std::min)(2 * y, h - 1);
            const auto at = [&](int px, int py) { return now[(static_cast<size_t>(py) * w + px) * 4 + k]; };
            next[(static_cast<size_t>(y) * nw + x) * 4 + k] = (at(x0, y0) + at(x1, y0) + at(x0, y1) + at(x1, y1)) * 0.25f;
        }
        now.swap(next); w = nw; h = nh;
    }
    return std::fclose(f) == 0 && good;
}

Plane resize(const Plane& in, int w, int h, int nw, int nh)
{
    Plane out(static_cast<size_t>(nw) * nh);
    for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x) {
        // the mean of the area when it gets smaller, between the pixels when it gets larger
        const float sx = static_cast<float>(w) / nw, sy = static_cast<float>(h) / nh;
        const int n = (std::max)(1, static_cast<int>(std::ceil((std::max)(sx, sy))));
        float sum = 0;
        for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
            const float fx = (std::min)((std::max)((x + (i + 0.5f) / n) * sx - 0.5f, 0.0f), w - 1.0f), fy = (std::min)((std::max)((y + (j + 0.5f) / n) * sy - 0.5f, 0.0f), h - 1.0f);
            const int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy), x1 = (std::min)(x0 + 1, w - 1), y1 = (std::min)(y0 + 1, h - 1);
            const float tx = fx - x0, ty = fy - y0;
            sum += (in[y0 * w + x0] * (1 - tx) + in[y0 * w + x1] * tx) * (1 - ty) + (in[y1 * w + x0] * (1 - tx) + in[y1 * w + x1] * tx) * ty;
        }
        out[static_cast<size_t>(y) * nw + x] = sum / (n * n);
    }
    return out;
}

Plane blur(const Plane& in, int n, float radius)
{
    const int reach = (std::max)(1, static_cast<int>(radius * 2.5f));
    std::vector<float> weight(reach + 1);
    float all = 0;
    for (int i = 0; i <= reach; ++i) { weight[i] = std::exp(-0.5f * i * i / (radius * radius)); all += i ? 2 * weight[i] : weight[i]; }
    Plane now = in, next(in.size());
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            float sum = 0;
            for (int i = -reach; i <= reach; ++i) {
                const int px = pass ? x : x + i, py = pass ? y + i : y;
                if (px >= 0 && py >= 0 && px < n && py < n) sum += now[py * n + px] * weight[std::abs(i)];
            }
            next[y * n + x] = sum / all;
        }
        now.swap(next);
    }
    return now;
}

// -------------------------------------------------------------------------------------------------------------- the cloud

// Density in a cube of n x n x n cells. Edge of a cell = 1. z = 0 is the side of the camera, y = 0 the top.
struct Cloud
{
    int n = 0;
    std::vector<float> density;
    float most = 0;
    std::vector<uint8_t> coarse;        // largest density in blocks of 8 cells, in 1/255 of `most`, rounded up
    int blocks = 0;

    float at(int x, int y, int z) const { return density[(static_cast<size_t>(z) * n + y) * n + x]; }
    void ready()
    {
        most = *std::max_element(density.begin(), density.end());
        blocks = (n + 7) / 8;
        coarse.assign(static_cast<size_t>(blocks) * blocks * blocks, 0);
        if (most <= 0) return;
        for (int z = 0; z < n; ++z) for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            uint8_t& c = coarse[(static_cast<size_t>(z / 8) * blocks + y / 8) * blocks + x / 8];
            c = (std::max)(c, static_cast<uint8_t>(std::ceil(at(x, y, z) / most * 255.0f)));
        }
    }
};

float hash(int x, int y, int z, int seed)
{
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(z) * 2147483647u + static_cast<uint32_t>(seed) * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h = (h ^ (h >> 16)) * 2246822519u;
    return ((h ^ (h >> 13)) & 0xFFFFFF) / 16777216.0f;
}

float noise(float x, float y, float z, int seed)
{
    const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    float t[3] = { x - fx, y - fy, z - fz };
    for (float& v : t) v = v * v * (3 - 2 * v);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy), iz = static_cast<int>(fz);
    float sum = 0;
    for (int i = 0; i < 8; ++i)
        sum += hash(ix + (i & 1), iy + (i >> 1 & 1), iz + (i >> 2), seed) * ((i & 1) ? t[0] : 1 - t[0]) * ((i & 2) ? t[1] : 1 - t[1]) * ((i & 4) ? t[2] : 1 - t[2]);
    return sum;
}

// How far the smoke reaches to both sides of the middle plane: the picture is blown up like a balloon. The painted light gives it lumps.
Cloud cloudFromPicture(const Plane& alpha, const Plane& light, int n, float depth, float bump, int seed)
{
    Cloud cloud;
    cloud.n = n;
    cloud.density.assign(static_cast<size_t>(n) * n * n, 0.0f);
    Plane thick(alpha.size());
    float top = 0;
    {   // the thickest parts, without single pixels
        for (size_t i = 0; i < alpha.size(); ++i) thick[i] = -std::log(1.0f - (std::min)(alpha[i], 0.985f));
        std::vector<float> sorted = blur(thick, n, n / 40.0f);
        std::sort(sorted.begin(), sorted.end());
        top = sorted[sorted.size() * 99 / 100];
    }
    if (top < 1e-3f) { cloud.ready(); return cloud; }
    // height u with laplace(u) = -(is there smoke), 0 outside
    const Plane wide = blur(thick, n, n / 64.0f);
    Plane source(alpha.size()), u(alpha.size(), 0.0f);
    for (size_t i = 0; i < source.size(); ++i) source[i] = (std::min)(wide[i] / (0.35f * top), 1.0f);
    for (int size = 8, before = 0; ; before = size, size = (std::min)(size * 2, n)) {     // from coarse to fine
        static thread_local Plane coarse;
        const Plane s = resize(source, n, n, size, size);
        coarse = before ? resize(coarse, before, before, size, size) : Plane(static_cast<size_t>(size) * size, 0.0f);
        const float cell = 1.0f / size;
        for (int round = 0; round < 120; ++round) for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const float l = x ? coarse[y * size + x - 1] : 0, r = x + 1 < size ? coarse[y * size + x + 1] : 0, a = y ? coarse[(y - 1) * size + x] : 0, b = y + 1 < size ? coarse[(y + 1) * size + x] : 0;
            const float want = 0.25f * (l + r + a + b + s[y * size + x] * cell * cell) * s[y * size + x];
            float& v = coarse[y * size + x];
            v += 1.6f * (want - v);
        }
        if (size == n) { u = coarse; break; }
    }
    const float highest = (std::max)(*std::max_element(u.begin(), u.end()), 1e-9f);
    // painted light: bright = nearer to the camera, dark = deeper. Only its lumps count, not its wide run.
    Plane lumps(alpha.size(), 0.0f);
    {
        Plane weighted(alpha.size());
        for (size_t i = 0; i < weighted.size(); ++i) weighted[i] = light[i] * alpha[i];
        const Plane a = blur(weighted, n, n / 12.0f), b = blur(alpha, n, n / 12.0f), c = blur(weighted, n, n / 90.0f), d = blur(alpha, n, n / 90.0f);
        float spread = 0, all = 0;
        for (size_t i = 0; i < lumps.size(); ++i) { lumps[i] = d[i] > 0.02f && b[i] > 0.02f ? c[i] / d[i] - a[i] / b[i] : 0.0f; spread += lumps[i] * lumps[i] * alpha[i]; all += alpha[i]; }
        spread = std::sqrt(spread / (std::max)(all, 1e-6f));
        for (float& v : lumps) v = spread > 1e-4f ? (std::min)((std::max)(v / (2.0f * spread), -1.0f), 1.0f) : 0.0f;
    }
    std::vector<float> column(n);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        const size_t i = static_cast<size_t>(y) * n + x;
        if (thick[i] <= 1e-4f) continue;
        const float half = (std::max)(0.40f * n * std::sqrt(u[i] / highest), 1.5f);
        const float front = half * (1.0f + bump * 0.45f * lumps[i]), back = half;
        float sum = 0;
        for (int z = 0; z < n; ++z) {
            const float place = z + 0.5f - 0.5f * n, inside = place < 0 ? 1.0f + place / front : 1.0f - place / back;
            float v = (std::min)((std::max)(inside * 4.0f, 0.0f), 1.0f);
            if (v > 0) {        // lumps inside and at the back
                const float s = 5.0f / n, k = noise(x * s, y * s, z * s, seed) * 0.6f + noise(x * s * 2.3f, y * s * 2.3f, z * s * 2.3f, seed + 1) * 0.4f;
                v *= 0.25f + 1.5f * (std::max)(k - 0.2f, 0.0f);
            }
            column[z] = v;
            sum += v;
        }
        if (sum <= 0) { column[n / 2] = 1; sum = 1; }
        // the opacity of the picture says how thick the smoke is here
        const float want = depth * std::pow((std::min)(thick[i] / top, 1.5f), 0.8f);
        for (int z = 0; z < n; ++z) cloud.density[(static_cast<size_t>(z) * n + y) * n + x] = column[z] * want / sum;
    }
    cloud.ready();
    return cloud;
}

// -------------------------------------------------------------------------------------------------------------- the light

// The way to the next place where the light changes its direction. False: it leaves the cloud.
bool fly(const Cloud& c, float p[3], const float d[3], Random& random)
{
    const float n = static_cast<float>(c.n);
    float left = -std::log(1.0f - random.unit());       // optical way to go in the coarse density
    for (int guard = 0; guard < 4096; ++guard) {
        if (!(p[0] > 0 && p[1] > 0 && p[2] > 0 && p[0] < n && p[1] < n && p[2] < n)) return false;
        const int b[3] = { static_cast<int>(p[0]) / 8, static_cast<int>(p[1]) / 8, static_cast<int>(p[2]) / 8 };
        const float dense = c.coarse[(static_cast<size_t>(b[2]) * c.blocks + b[1]) * c.blocks + b[0]] * c.most / 255.0f;
        float edge = 1e9f;                              // way to the end of the block
        for (int k = 0; k < 3; ++k) if (std::fabs(d[k]) > 1e-9f) edge = (std::min)(edge, ((d[k] > 0 ? (b[k] + 1) * 8.0f : b[k] * 8.0f) - p[k]) / d[k]);
        edge = (std::max)(edge, 0.0f) + 1e-3f;
        if (dense * edge < left) {
            left -= dense * edge;
            for (int k = 0; k < 3; ++k) p[k] += d[k] * edge;
            continue;
        }
        const float way = left / dense;
        for (int k = 0; k < 3; ++k) p[k] += d[k] * way;
        const int x = static_cast<int>(p[0]), y = static_cast<int>(p[1]), z = static_cast<int>(p[2]);
        if (p[0] <= 0 || p[1] <= 0 || p[2] <= 0 || x >= c.n || y >= c.n || z >= c.n) return false;
        if (random.unit() * dense < c.at(x, y, z)) return true;
        left = -std::log(1.0f - random.unit());
    }
    return false;
}

// Henyey and Greenstein: smoke sends most light on in about the same direction.
void turn(float d[3], float g, Random& random)
{
    const float s = (1 - g * g) / (1 - g + 2 * g * random.unit()), cosine = (std::max)(-1.0f, (std::min)(1.0f, (1 + g * g - s * s) / (2 * g)));
    const float sine = std::sqrt((std::max)(0.0f, 1 - cosine * cosine)), angle = 6.2831853f * random.unit();
    float a[3];
    if (std::fabs(d[2]) < 0.9f) { a[0] = d[1]; a[1] = -d[0]; a[2] = 0; } else { a[0] = 0; a[1] = d[2]; a[2] = -d[1]; }
    const float length = 1.0f / std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    for (float& v : a) v *= length;
    const float b[3] = { d[1] * a[2] - d[2] * a[1], d[2] * a[0] - d[0] * a[2], d[0] * a[1] - d[1] * a[0] };
    const float ca = std::cos(angle) * sine, sa = std::sin(angle) * sine;
    for (int k = 0; k < 3; ++k) d[k] = d[k] * cosine + a[k] * ca + b[k] * sa;
}

enum Side { Right, Left, Above, Below, Behind, Front, Sides };

// Six values for each pixel. The smoke is white, so a path backwards from the camera always ends outside, and the share of the paths that end in
// a direction is the light that arrives from there. The six values are the best fit of the formula in the README to all directions.
void lightOf(const Cloud& cloud, int size, int paths, uint64_t seed, std::vector<float>& out)
{
    const int n = cloud.n;
    // The integral of w_i * w_j over all directions: 2 pi / 5 on the diagonal, 0 for two sides opposite each other, pi / 15 for the others.
    const double pi = 3.14159265358979, diagonal = 2 * pi / 5, other = pi / 15;
    out.assign(static_cast<size_t>(size) * size * Sides, 0.0f);
    for (int py = 0; py < size; ++py) for (int px = 0; px < size; ++px) {
        Random random(seed + static_cast<uint64_t>(py) * size + px);
        double found[Sides] = {};
        int good = 0;
        const float cx = (px + 0.5f) * n / size, cy = (py + 0.5f) * n / size;
        const int ix = static_cast<int>(cx), iy = static_cast<int>(cy);
        double column = 0;
        for (int k = 0; k < n; ++k) column += cloud.at(ix, iy, k);
        if (column <= 1e-6) { out[(static_cast<size_t>(py) * size + px) * Sides] = -1.0f; continue; }
        const double hit = 1 - std::exp(-column);
        for (int path = 0; path < paths; ++path) {
            // the first place: always inside the smoke, evenly spread over the paths
            double want = -std::log(1 - hit * ((path + random.unit()) / paths));
            int k = 0;
            for (; k + 1 < n && want > cloud.at(ix, iy, k); ++k) want -= cloud.at(ix, iy, k);
            const float here = cloud.at(ix, iy, k);
            float p[3] = { ix + random.unit(), iy + random.unit(), k + (here > 0 ? (std::min)(static_cast<float>(want / here), 0.999f) : 0.5f) };
            float d[3] = { 0, 0, 1 };
            int events = 0;
            do turn(d, 0.6f, random); while (fly(cloud, p, d, random) && ++events < 400);
            // y goes down in the picture
            const float w[Sides] = { d[0] > 0 ? d[0] * d[0] : 0, d[0] < 0 ? d[0] * d[0] : 0, d[1] < 0 ? d[1] * d[1] : 0, d[1] > 0 ? d[1] * d[1] : 0, d[2] > 0 ? d[2] * d[2] : 0, d[2] < 0 ? d[2] * d[2] : 0 };
            for (int s = 0; s < Sides; ++s) found[s] += w[s];
            ++good;
        }
        float* const o = &out[(static_cast<size_t>(py) * size + px) * Sides];
        // The best six values that are not below 0 (one after the other, until they stand still).
        double fit[Sides] = { 0.25, 0.25, 0.25, 0.25, 0.25, 0.25 };
        for (int round = 0; round < 40; ++round) for (int s = 0; s < Sides; ++s) {
            double rest = found[s] / good * pi;
            for (int t = 0; t < Sides; ++t) if (t != s && (t ^ 1) != s) rest -= other * fit[t];
            fit[s] = (std::min)((std::max)(rest / diagonal, 0.0), 2.0);
        }
        for (int s = 0; s < Sides; ++s) o[s] = static_cast<float>(fit[s]);
    }
}

// Pixels without smoke get the values of their neighbours, step by step.
void fillEmpty(std::vector<float>& six, int size)
{
    std::vector<uint8_t> known(static_cast<size_t>(size) * size);
    size_t open = 0;
    for (size_t i = 0; i < known.size(); ++i) { known[i] = six[i * Sides] > -0.5f || six[i * Sides + 1] != 0.0f; open += !known[i]; }
    if (open == known.size()) { for (float& v : six) v = 0.25f; return; }
    while (open) {
        std::vector<uint8_t> now = known;
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const size_t i = static_cast<size_t>(y) * size + x;
            if (known[i]) continue;
            float sum[Sides] = {};
            int count = 0;
            for (int j = -1; j <= 1; ++j) for (int k = -1; k <= 1; ++k) {
                const int nx = x + k, ny = y + j;
                if (nx < 0 || ny < 0 || nx >= size || ny >= size || !known[static_cast<size_t>(ny) * size + nx]) continue;
                for (int s = 0; s < Sides; ++s) sum[s] += six[(static_cast<size_t>(ny) * size + nx) * Sides + s];
                ++count;
            }
            if (!count) continue;
            for (int s = 0; s < Sides; ++s) six[i * Sides + s] = sum[s] / count;
            now[i] = 1; --open;
        }
        known.swap(now);
    }
}

// Takes out the grain: a small blur that does not mix pixels with very different opacity.
void smooth(std::vector<float>& six, const Plane& alpha, int size)
{
    std::vector<float> out(six.size());
    for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
        float sum[Sides] = {}, all = 0;
        for (int j = -2; j <= 2; ++j) for (int k = -2; k <= 2; ++k) {
            const int nx = x + k, ny = y + j;
            if (nx < 0 || ny < 0 || nx >= size || ny >= size) continue;
            const float step = (alpha[ny * size + nx] - alpha[y * size + x]) * 8.0f, w = std::exp(-(j * j + k * k) / 2.0f - step * step);
            for (int s = 0; s < Sides; ++s) sum[s] += w * six[(static_cast<size_t>(ny) * size + nx) * Sides + s];
            all += w;
        }
        for (int s = 0; s < Sides; ++s) out[(static_cast<size_t>(y) * size + x) * Sides + s] = sum[s] / all;
    }
    six.swap(out);
}

float lightFrom(const float* six, float x, float y, float z)
{
    return x * x * six[x > 0 ? Right : Left] + y * y * six[y > 0 ? Above : Below] + z * z * six[z > 0 ? Behind : Front];
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) { std::puts("sixway <picture.dds> [-frames X Y] [-size N] [-paths N] [-depth D] [-bump B] [-threads N] [-o FOLDER] [-preview FILE.ppm]"); return 1; }
    const std::string name = argv[1];
    std::string folder, preview;
    int fx = 1, fy = 1, size = 0, paths = 384, useThreads = 0;
    float depth = 6, bump = 0.5f;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&]() { return i + 1 < argc ? argv[++i] : "0"; };
        if (a == "-frames") { fx = std::atoi(next()); fy = std::atoi(next()); }
        else if (a == "-size") size = std::atoi(next());
        else if (a == "-paths") paths = std::atoi(next());
        else if (a == "-depth") depth = static_cast<float>(std::atof(next()));
        else if (a == "-bump") bump = static_cast<float>(std::atof(next()));
        else if (a == "-threads") useThreads = std::atoi(next());
        else if (a == "-o") folder = next();
        else if (a == "-preview") preview = next();
        else { std::printf("unknown option %s\n", a.c_str()); return 1; }
    }
    Picture in;
    std::string error;
    if (!readDds(name, in, error)) { std::printf("%s %s\n", name.c_str(), error.c_str()); return 1; }
    if (fx < 1 || fy < 1 || in.width % fx || in.height % fy) { std::puts("the frames do not divide the picture"); return 1; }
    const int fw = in.width / fx, fh = in.height / fy;
    if (!size) size = (std::min)((std::max)(fw, fh), 256);
    if (size < 8 || size > 512 || paths < 1 || depth <= 0) { std::puts("a number is out of range"); return 1; }
    int n = 16;
    while (n < size && n < 128) n *= 2;

    const int count = fx * fy;
    std::vector<std::vector<float>> frames(count);
    std::vector<Plane> alphas(count);
    std::atomic<int> job(0);
    const auto work = [&]() {
        for (int f; (f = job++) < count;) {
            Plane alpha(static_cast<size_t>(fw) * fh), light(alpha.size());
            for (int y = 0; y < fh; ++y) for (int x = 0; x < fw; ++x) {
                const float* const p = &in.rgba[(static_cast<size_t>(f / fx * fh + y) * in.width + f % fx * fw + x) * 4];
                alpha[y * fw + x] = p[3];
                light[y * fw + x] = p[0] * 0.3f + p[1] * 0.59f + p[2] * 0.11f;
            }
            alphas[f] = resize(alpha, fw, fh, size, size);
            // one seed for all frames: the lumps inside stay when the frames change
            const Cloud cloud = cloudFromPicture(resize(alpha, fw, fh, n, n), resize(light, fw, fh, n, n), n, depth, bump, 7);
            lightOf(cloud, size, paths, 1, frames[f]);
            fillEmpty(frames[f], size);
            smooth(frames[f], alphas[f], size);
        }
    };
    std::vector<std::thread> threads;
    for (unsigned i = 1; i < (useThreads > 0 ? static_cast<unsigned>(useThreads) : (std::max)(1u, std::thread::hardware_concurrency())); ++i) threads.emplace_back(work);
    work();
    for (std::thread& t : threads) t.join();

    const int w = fx * size, h = fy * size;
    std::vector<float> a(static_cast<size_t>(w) * h * 4), b(a.size());
    double mean[Sides] = {}, all = 0, cut = 0;
    for (int f = 0; f < count; ++f) for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
        const float* const s = &frames[f][(static_cast<size_t>(y) * size + x) * Sides];
        const size_t o = (static_cast<size_t>(f / fx * size + y) * w + f % fx * size + x) * 4;
        const auto store = [](float v) { return std::sqrt((std::min)((std::max)(v, 0.0f), 2.0f) * 0.5f); };
        a[o] = store(s[Right]); a[o + 1] = store(s[Above]); a[o + 2] = store(s[Behind]); a[o + 3] = 1;
        b[o] = store(s[Left]); b[o + 1] = store(s[Below]); b[o + 2] = store(s[Front]); b[o + 3] = 1;
        const float alpha = alphas[f][y * size + x];
        for (int k = 0; k < Sides; ++k) { mean[k] += alpha * s[k]; if (s[k] > 1.99f) cut += alpha; }
        all += alpha;
    }
    std::string base = name.substr(0, name.rfind('.'));
    if (!folder.empty()) { const size_t slash = base.find_last_of("/\\"); base = folder + "/" + (slash == std::string::npos ? base : base.substr(slash + 1)); }
    if (!writeDds(base + "_6a.dds", w, h, a) || !writeDds(base + "_6b.dds", w, h, b)) { std::printf("%s_6a.dds or _6b.dds cannot be written\n", base.c_str()); return 1; }
    all = (std::max)(all, 1e-9);
    std::printf("%s: %d x %d frames, %d x %d each; mean right %.3f left %.3f above %.3f below %.3f behind %.3f front %.3f, together %.3f; at the end of the range %.2f %%\n", base.c_str(), fx, fy, size, size,
                mean[Right] / all, mean[Left] / all, mean[Above] / all, mean[Below] / all, mean[Behind] / all, mean[Front] / all,
                (mean[0] + mean[1] + mean[2] + mean[3] + mean[4] + mean[5]) / all / 6, 100 * cut / all / Sides);

    if (!preview.empty()) {
        // First row: opacity and the six pictures of the middle frame. Second row: the smoke before a blue sky, sun from the left, above, behind, in front, and light from everywhere.
        const int f = count / 2, tiles = 7;
        std::vector<uint8_t> out(static_cast<size_t>(size) * tiles * size * 2 * 3, 0);
        for (int row = 0; row < 2; ++row) for (int tile = 0; tile < tiles; ++tile) for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const float* const s = &frames[f][(static_cast<size_t>(y) * size + x) * Sides];
            const float alpha = alphas[f][y * size + x];
            float rgb[3];
            if (!row) rgb[0] = rgb[1] = rgb[2] = tile ? s[tile - 1] * 0.5f : alpha;
            else {
                static const float sun[7][3] = { { -0.8f, 0.6f, 0 }, { 0.8f, 0.6f, 0 }, { 0, 1, 0 }, { -0.4f, 0.5f, 0.768f }, { -0.4f, 0.5f, -0.768f }, { 0.6f, -0.8f, 0 }, { 0, 0, 0 } };
                const float direct = tile < 6 ? lightFrom(s, sun[tile][0], sun[tile][1], sun[tile][2]) : 0;
                const float sky = (s[Above] * 2 + s[Right] + s[Left] + s[Behind] + s[Front]) / 3;
                const float skyColour[3] = { 0.16f, 0.24f, 0.40f }, sunColour[3] = { 1.0f, 0.88f, 0.70f };
                for (int k = 0; k < 3; ++k) {
                    const float lit = tile < 6 ? direct * sunColour[k] * 1.6f + sky * skyColour[k] : 4 * (s[0] + s[1] + s[2] + s[3] + s[4] + s[5]) / 6 * 0.5f;
                    rgb[k] = lit * alpha + (1 - alpha) * (tile < 6 ? skyColour[k] * 0.8f : 0.1f);
                }
            }
            uint8_t* const o = &out[((static_cast<size_t>(row) * size + y) * size * tiles + tile * size + x) * 3];
            for (int k = 0; k < 3; ++k) o[k] = static_cast<uint8_t>(std::pow((std::min)((std::max)(rgb[k], 0.0f), 1.0f), 1 / 2.2f) * 255 + 0.5f);
        }
        if (FILE* const p = std::fopen(preview.c_str(), "wb")) {
            std::fprintf(p, "P6 %d %d 255\n", size * tiles, size * 2);
            std::fwrite(out.data(), 1, out.size(), p);
            std::fclose(p);
        }
    }
    return 0;
}
