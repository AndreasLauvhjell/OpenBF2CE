// [CHOSEN, not recovered] Free-standing tufts of grass. Used by Geom/EnhancedGrass.cpp (switch openbf2.gfx.enhanced.grassTufts).
// The grass meshes of the game are wide upright cards. Where a wide card meets the ground one sees a line, whatever its direction. Here every wide card is cut into narrow strips of its own
// picture, and three strips make one tuft: narrow at the foot, wider and bent outward at the tips, one strip for each third of the circle, so a tuft looks alike from all sides.
// What does not change: the area of the cards for each square metre (what hides a soldier; at most 6 % more), their height, and the part of the picture that is seen (all strips together show the whole card).
// Only plain numbers in here, no engine types, so the file can be tried outside the game.
#pragma once
#include "EnhancedGrassShapes.h"

namespace dice { namespace hfe { namespace geom { namespace grasstufts {

const unsigned int kVariants = 16;              // a power of two
const unsigned int kFans = 3;                   // strips in one tuft
const float kFootWidth = 0.8f;                  // width at the ground and at the tips, as a part of the mean width
const float kTipWidth = 1.2f;
const float kEdgeDrop = 0.05f;                  // the outer tips are this part of the height lower than the middle ones
const float kLean = 0.16f;                      // how far the tips bend outward, as a part of the height
const float kApart = 0.30f;                     // how far a strip stands from the middle of the tuft, as a part of its width, so that the strips do not hide each other
const float kRound = 0.18f;                     // how far the middle of a strip comes forward: the foot is an arc, not a line
const float kClumpSize = 1.6f;                  // metres between the clumps that the tufts draw together to
const float kClumpPull = 0.10f;                 // part of the way to the middle of the clump
const float kClumpMost = 0.12f;                 // metres, never farther than this

// From fine to coarse. across, up = vertices of one strip; width = factor on the width of the strips.
struct Detail { unsigned int across, up; float width; };
const unsigned int kDetails = 6;
inline const Detail& detail(unsigned int level)
{
    static const Detail k[kDetails] = { { 3, 3, 1.0f }, { 3, 2, 1.0f }, { 2, 2, 1.0f }, { 2, 2, 1.5f }, { 2, 2, 2.2f }, { 2, 2, 3.5f } };
    return k[level];
}

struct Source { float x, y, z, u, v, sway, color; };                                    // one vertex of the mesh of the game
struct Vertex { float x, y, z, u, v, sway, color; unsigned char side; };                // side 1..15 = the direction this vertex faces, in steps of 24 degrees from +x to +z
struct Mesh { std::vector<Vertex> vertices; std::vector<unsigned short> indices; };
struct Tufts
{
    std::vector<Mesh> variants;                 // empty = this type is no wall of grass
    unsigned int lattice;                       // tufts along one side of a cell
    Tufts() : lattice(0) {}
    unsigned int vertexCount() const { return variants.empty() ? 0u : static_cast<unsigned int>(variants[0].vertices.size()); }
    unsigned int indexCount() const { return variants.empty() ? 0u : static_cast<unsigned int>(variants[0].indices.size()); }
};

// lattice = tufts along one side of a cell in the original. crossing = the cards go through one point (grassshape::Shape): then only wide cards are grass, narrow ones are the picture of one plant.
inline void makeTufts(const std::vector<Source>& mesh, const std::vector<unsigned short>& indices, bool crossing, unsigned int lattice, unsigned int level, Tufts& out)
{
    out = Tufts();
    if (mesh.empty() || indices.empty() || indices.size() % 6 != 0 || lattice == 0) return;
    float lowest = 1e9f;
    for (const Source& s : mesh) lowest = (std::min)(lowest, s.y);
    struct Wall { grassshape::Card card; float width, height; bool turned; };           // turned = its triangles run the other way round
    std::vector<Wall> walls;
    float length = 0.0f, area = 0.0f;
    for (std::size_t i = 0; i < indices.size(); i += 6)
    {
        Wall w;
        for (int k = 0; k < 6; ++k) if (indices[i + k] >= mesh.size()) return;
        if (!grassshape::makeCard(&mesh[0].x, sizeof(Source), &indices[i], lowest, w.card)) return;
        const Source& a = mesh[w.card.corner[0]]; const Source& b = mesh[w.card.corner[1]]; const Source& c = mesh[w.card.corner[2]]; const Source& d = mesh[w.card.corner[3]];
        w.width = 0.5f * (std::hypot(b.x - a.x, b.z - a.z) + std::hypot(d.x - c.x, d.z - c.z));
        w.height = 0.5f * (c.y + d.y - a.y - b.y);
        const float dx = std::cos(w.card.yaw), dz = std::sin(w.card.yaw);
        const Source* const t[3] = { &mesh[indices[i]], &mesh[indices[i + 1]], &mesh[indices[i + 2]] };
        const float ax = (t[1]->x - t[0]->x) * dx + (t[1]->z - t[0]->z) * dz, bx = (t[2]->x - t[0]->x) * dx + (t[2]->z - t[0]->z) * dz;
        w.turned = ax * (t[2]->y - t[0]->y) - bx * (t[1]->y - t[0]->y) < 0.0f;
        length += w.width; area += w.width * w.height;
        walls.push_back(w);
    }
    const float meanHeight = area / length;
    if (crossing && length / walls.size() < 1.3f * meanHeight) return;

    const Detail& how = detail(level);
    const float target = (std::min)((std::max)(0.5f * meanHeight, 0.16f), 0.42f) * how.width;       // metres, before the size of the tuft
    const float tufts = (std::max)(length / (target * kFans), 1.0f);                                 // in place of one mesh
    out.lattice = (std::max)(lattice, static_cast<unsigned int>(std::sqrt(tufts) * lattice + 0.5f));

    out.variants.resize(kVariants);
    float made = 0.0f;          // area of all variants
    // area of a strip of width 1 and height 1: the lower outer tips take a little away
    const float topRow = how.up == 3 ? 0.5f : 0.0f, widthBelow = kFootWidth + (kTipWidth - kFootWidth) * topRow;
    const float filled = 0.5f * (kFootWidth + kTipWidth) - (how.across == 3 ? 0.5f * kEdgeDrop * widthBelow : 0.0f);
    const unsigned int strips = kVariants * kFans;
    std::vector<float> widths(strips);
    std::vector<const Wall*> of(strips);
    std::vector<float> middle(strips);
    for (unsigned int s = 0; s < strips; ++s)
    {
        float at = length * (s + 0.5f) / strips;
        std::size_t w = 0;
        while (w + 1 < walls.size() && at > walls[w].width) at -= walls[w++].width;
        of[s] = &walls[w];
        widths[s] = (std::min)(target, walls[w].width);
        const float half = 0.5f * widths[s] / walls[w].width;
        middle[s] = (std::min)((std::max)(at / walls[w].width, half), 1.0f - half);
        made += widths[s] * walls[w].height * filled;
    }
    // the same area for each square metre as the cards of the game; the arc of the foot adds 6 % at most
    const float scale = area * lattice * lattice * kVariants / (made * out.lattice * out.lattice);

    for (unsigned int variant = 0; variant < kVariants; ++variant)
    {
        Mesh& m = out.variants[variant];
        const auto random = [&](unsigned int fan, unsigned int what) { return static_cast<float>(grassshape::hash(variant, fan, what, 91u) & 0xFFFFu) / 65535.0f; };
        const float start = 6.2831853f * random(9u, 0u);
        for (unsigned int fan = 0; fan < kFans; ++fan)
        {
            const unsigned int s = variant + kVariants * fan;           // strips from different places of the cards
            const Wall& w = *of[s];
            const Source* const corner[4] = { &mesh[w.card.corner[0]], &mesh[w.card.corner[1]], &mesh[w.card.corner[2]], &mesh[w.card.corner[3]] };
            const float width = widths[s] * scale, part = widths[s] / w.width;
            const float facing = start + 2.0943951f * fan + 0.4f * (random(fan, 1u) - 0.5f);           // the side one sees, a third of the circle for each strip
            const float nx = std::cos(facing), nz = std::sin(facing);
            // the shaders cull clockwise and the world is left-handed: with triangles that run along, along + up one sees the side of up x along
            const float dx = w.turned ? nz : -nz, dz = w.turned ? -nx : nx;
            const float lean = kLean * w.height * (0.6f + 0.8f * random(fan, 2u)), off = 0.10f * width * (2.0f * random(fan, 3u) - 1.0f);
            const bool mirrored = random(fan, 4u) < 0.5f;
            const unsigned short first = static_cast<unsigned short>(m.vertices.size());
            for (unsigned int row = 0; row < how.up; ++row)
            {
                const float t = static_cast<float>(row) / (how.up - 1u);
                for (unsigned int column = 0; column < how.across; ++column)
                {
                    const float q = static_cast<float>(column) / (how.across - 1u) - 0.5f;          // -0.5..0.5
                    const float along = q * width * (kFootWidth + (kTipWidth - kFootWidth) * t) + off;
                    const float a = middle[s] + (mirrored ? -q : q) * part;                          // place on the card, 0..1
                    const auto blend = [&](float Source::*f) { return (corner[0]->*f * (1.0f - a) + corner[1]->*f * a) * (1.0f - t) + (corner[2]->*f * (1.0f - a) + corner[3]->*f * a) * t; };
                    const float out2 = lean * t * t + width * (kApart + (how.across == 3 ? kRound * (1.0f - 4.0f * q * q) : 0.0f));
                    Vertex v;
                    v.x = dx * along + nx * out2;
                    v.z = dz * along + nz * out2;
                    v.y = blend(&Source::y) - (how.across == 3 && column != 1 && row + 1 == how.up ? kEdgeDrop * w.height : 0.0f);
                    v.u = blend(&Source::u); v.v = blend(&Source::v); v.color = blend(&Source::color);
                    const float low = corner[0]->sway * (1.0f - a) + corner[1]->sway * a, high = corner[2]->sway * (1.0f - a) + corner[3]->sway * a;
                    v.sway = low + (high - low) * std::pow(t, 1.6f);                                 // the foot stands, the tips bend
                    const float faceX = nx + dx * q, faceZ = nz + dz * q;                            // round, not flat
                    float turn = std::atan2(faceZ, faceX) / 6.2831853f;
                    turn -= std::floor(turn);
                    v.side = static_cast<unsigned char>(1u + static_cast<unsigned int>(turn * 15.0f + 0.5f) % 15u);
                    m.vertices.push_back(v);
                }
            }
            for (unsigned int row = 0; row + 1 < how.up; ++row)
                for (unsigned int column = 0; column + 1 < how.across; ++column)
                {
                    const unsigned int p = first + row * how.across + column, r = p + how.across;
                    const unsigned int plain[6] = { p, p + 1, r + 1, p, r + 1, r }, other[6] = { p, r + 1, p + 1, p, r, r + 1 };
                    for (int k = 0; k < 6; ++k) m.indices.push_back(static_cast<unsigned short>(w.turned ? other[k] : plain[k]));
                }
        }
    }
}

// Grass stands in loose clumps: a tuft moves a little to the nearest of the points that lie scattered over the world. The number of tufts stays.
inline void clump(float& x, float& z)
{
    const int column = static_cast<int>(std::floor(x / kClumpSize)), row = static_cast<int>(std::floor(z / kClumpSize));
    float best = 1e9f, toX = 0.0f, toZ = 0.0f;
    for (int r = row - 1; r <= row + 1; ++r)
        for (int c = column - 1; c <= column + 1; ++c)
        {
            const unsigned int h = grassshape::hash(static_cast<unsigned int>(c), static_cast<unsigned int>(r), 23u, 29u);
            const float dx = (c + static_cast<float>(h & 0xFFFFu) / 65536.0f) * kClumpSize - x, dz = (r + static_cast<float>(h >> 16) / 65536.0f) * kClumpSize - z;
            if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; toX = dx; toZ = dz; }
        }
    const float pull = (std::min)(kClumpPull, kClumpMost / (std::sqrt(best) + 1e-4f));
    x += toX * pull; z += toZ * pull;
}

} } } }
