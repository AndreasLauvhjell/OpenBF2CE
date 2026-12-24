// [CHOSEN, not recovered] Shapes and places for grass without visible polygons and rows. Used by Geom/EnhancedGrass.cpp (switch openbf2.gfx.enhanced.grassShape).
// The grass meshes of the game are upright cards in a ring: a triangle, a five-sided or six-sided figure, some with chords through the middle. Each tuft on a map is the
// same figure on the same square net, so one sees the figures and the rows. Here each mesh gets kVariants versions with the cards moved, turned and bent a little,
// and the net becomes a scatter that has the same number of tufts for each square metre.
// A card is up to two metres wide. Seen from above each one was a long straight hedge, so a wide card is cut into up to four pieces that stand beside each other, each turned and moved.
// What does not change: the width of the grass and the height of every card, the height above the ground, the number of tufts. So grass hides as much as before.
// Only plain numbers in here, no engine types, so the file can be tried outside the game.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace dice { namespace hfe { namespace geom { namespace grassshape {

const unsigned int kVariants = 8;       // a power of two
const float kPiece = 0.45f;             // metres, about the width of one piece of a card
const unsigned int kTile = 32;          // the scatter repeats after this many tufts in each direction, a power of two

inline unsigned int mix(unsigned int h)
{
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return h;
}
inline unsigned int hash(unsigned int a, unsigned int b, unsigned int c, unsigned int d) { return mix(mix(mix(mix(a + 0x9E3779B9u) ^ (b * 0x85EBCA6Bu)) ^ (c * 0xC2B2AE35u)) ^ (d * 0x27D4EB2Fu)); }

struct Vertex { float x, y, z; unsigned int source, texture, textureEnd; float along; };     // source = vertex of the mesh that gives all other values. The u of the texture lies between those of texture and textureEnd: along = 0..1
struct Mesh { std::vector<Vertex> vertices; std::vector<unsigned short> indices; };
struct Shape
{
    std::vector<Mesh> variants;         // empty = the mesh of the game as it is (stones, rubbish, ferns, flowers)
    bool crossing;                      // the cards go through the middle, like a plant, and do not stand in a ring
    float radius;                       // metres from the middle to the farthest corner, over all variants, before the size of the tuft
    Shape() : crossing(false), radius(1.0f) {}
};

struct Card { unsigned int corner[4]; float x, z, yaw, half; unsigned int plane; };     // corners: low a, low b, high above a, high above b. Two cards in one plane = the front and the back of the same grass

// One card from two triangles that share an edge. False when it is not an upright rectangle that stands on the ground.
inline bool makeCard(const float* p, std::size_t stride, const unsigned short* t, float lowest, Card& c)
{
    unsigned int v[4]; unsigned int n = 0;
    for (int i = 0; i < 6; ++i)
    {
        bool known = false;
        for (unsigned int k = 0; k < n; ++k) known = known || v[k] == t[i];
        if (known) continue;
        if (n == 4) return false;
        v[n++] = t[i];
    }
    if (n != 4) return false;
    const auto at = [&](unsigned int i, int axis) { return reinterpret_cast<const float*>(reinterpret_cast<const unsigned char*>(p) + i * stride)[axis]; };
    std::sort(v, v + 4, [&](unsigned int a, unsigned int b) { return at(a, 1) < at(b, 1); });
    const auto flat = [&](unsigned int a, unsigned int b) { const float x = at(a, 0) - at(b, 0), z = at(a, 2) - at(b, 2); return std::sqrt(x * x + z * z); };
    if (flat(v[0], v[2]) > flat(v[0], v[3])) std::swap(v[2], v[3]);
    const float low = flat(v[0], v[1]), high = flat(v[2], v[3]);
    const float height = (std::min)(at(v[2], 1), at(v[3], 1)) - (std::max)(at(v[0], 1), at(v[1], 1));
    if (low < 0.05f || height < 0.05f || high < 0.6f * low || high > 1.6f * low) return false;
    if (std::fabs(at(v[0], 1) - at(v[1], 1)) > 0.3f * height || std::fabs(at(v[2], 1) - at(v[3], 1)) > 0.6f * height || at(v[0], 1) - lowest > 0.3f * height) return false;
    if (flat(v[0], v[2]) > 0.5f * height + 0.2f * low || flat(v[1], v[3]) > 0.5f * height + 0.2f * low) return false;       // leans too much: a leaf, not a wall of grass
    for (int i = 0; i < 4; ++i) c.corner[i] = v[i];
    c.x = 0.5f * (at(v[0], 0) + at(v[1], 0)); c.z = 0.5f * (at(v[0], 2) + at(v[1], 2));
    c.yaw = std::atan2(at(v[1], 2) - at(v[0], 2), at(v[1], 0) - at(v[0], 0)); c.half = 0.5f * low; c.plane = 0u;
    return true;
}

// positions = x, y, z of the first vertex, stride in bytes. keepOrder: the vertices must keep their numbers (types with Skew); then the mesh stays as it is when cards share corners.
inline void makeShape(const float* positions, std::size_t stride, unsigned int vertexCount, const unsigned short* indices, unsigned int indexCount, bool keepOrder, Shape& shape)
{
    shape = Shape();
    const auto at = [&](unsigned int i, int axis) { return reinterpret_cast<const float*>(reinterpret_cast<const unsigned char*>(positions) + i * stride)[axis]; };
    float lowest = 1e9f, far2 = 0.0f;
    for (unsigned int i = 0; i < vertexCount; ++i) { lowest = (std::min)(lowest, at(i, 1)); far2 = (std::max)(far2, at(i, 0) * at(i, 0) + at(i, 2) * at(i, 2)); }
    shape.radius = (std::max)(std::sqrt(far2), 0.05f);
    if (vertexCount == 0 || indexCount < 6 || indexCount % 6 != 0 || indexCount / 6 > 64) return;
    std::vector<Card> cards(indexCount / 6);
    std::vector<unsigned int> uses(vertexCount, 0u);
    for (unsigned int i = 0; i < cards.size(); ++i)
    {
        for (int k = 0; k < 6; ++k) if (indices[6 * i + k] >= vertexCount) return;
        if (!makeCard(positions, stride, indices + 6 * i, lowest, cards[i])) return;       // one part is no upright card: a stone, a box, a fern. The mesh stays
        for (int k = 0; k < 4; ++k) ++uses[cards[i].corner[k]];
    }
    unsigned int planes = 0;
    for (unsigned int i = 0; i < cards.size(); ++i)
    {
        unsigned int same = i;
        for (unsigned int k = 0; k < i && same == i; ++k)
            if (std::hypot(cards[i].x - cards[k].x, cards[i].z - cards[k].z) < 0.03f * cards[i].half && std::fabs(cards[i].half - cards[k].half) < 0.03f * cards[i].half && std::fabs(std::sin(cards[i].yaw - cards[k].yaw)) < 0.03f) same = k;
        cards[i].plane = same == i ? planes++ : cards[same].plane;
    }
    bool shared = false, unused = false;
    for (unsigned int i = 0; i < vertexCount; ++i) { shared = shared || uses[i] > 1; unused = unused || uses[i] == 0; }
    if (keepOrder && (shared || unused)) return;
    float middleX = 0.0f, middleZ = 0.0f, spread = 0.0f, length = 0.0f;
    for (const Card& c : cards) { middleX += c.x; middleZ += c.z; length += 2.0f * c.half; }
    middleX /= cards.size(); middleZ /= cards.size(); length /= cards.size();
    for (const Card& c : cards) spread += (c.x - middleX) * (c.x - middleX) + (c.z - middleZ) * (c.z - middleZ);
    spread = std::sqrt(spread / cards.size());          // how far the cards stand from the middle, stays the same
    shape.crossing = spread < 0.12f * length;
    const float turn = shape.crossing ? 0.26f : 0.52f;                                      // radians to each side: 15 and 30 degrees. The cards are seen from one side only, so they keep their direction roughly
    const float limit = 1.2f * shape.radius;                                                // no corner farther out than this
    std::vector<unsigned int> pieces(cards.size(), 1u);
    unsigned int pieceCount = 0;
    for (unsigned int i = 0; i < cards.size(); ++i)
    {
        if (!keepOrder && cards.size() <= 16) pieces[i] = static_cast<unsigned int>((std::min)((std::max)(2.0f * cards[i].half / kPiece + 0.5f, 1.0f), 4.0f));
        pieceCount += pieces[i];
    }
    shape.variants.resize(kVariants);
    for (unsigned int variant = 0; variant < kVariants; ++variant)
    {
        Mesh& mesh = shape.variants[variant];
        const auto random = [&](unsigned int card, unsigned int what) { return static_cast<float>(hash(variant, card, what, 77u) & 0xFFFFu) / 65535.0f; };      // 0..1
        const bool inPlace = !shared && !unused && pieceCount == cards.size();
        mesh.vertices.resize(inPlace ? vertexCount : 4 * pieceCount);
        mesh.indices.resize(6 * pieceCount);
        unsigned int written = 0;
        std::vector<float> front(planes);
        for (std::size_t i = cards.size(); i-- > 0;) front[cards[i].plane] = cards[i].yaw;
        std::vector<unsigned int> rank(planes);         // which card stands nearest to the middle, another one in each variant
        for (unsigned int i = 0; i < planes; ++i) rank[i] = i;
        for (unsigned int i = planes; i-- > 1;) std::swap(rank[i], rank[hash(variant, i, 8u, 77u) % (i + 1u)]);
        const float start = 6.2831853f * random(999u, 0u);
        for (unsigned int i = 0; i < cards.size(); ++i)
        {
            const Card& c = cards[i];
            float distance = spread * std::sqrt(2.0f * (rank[c.plane] + 0.5f) / planes);        // the same mean square distance as before
            distance = (std::max)(distance, 0.10f * c.half * 2.0f * random(c.plane, 1u));
            const float around = start + 2.3999632f * c.plane + 0.5f * (random(c.plane, 2u) - 0.5f), yaw = c.yaw + turn * (2.0f * random(c.plane, 3u) - 1.0f);
            const float dx = std::cos(yaw), dz = std::sin(yaw);
            float x = std::cos(around) * distance, z = std::sin(around) * distance;
            for (int k = 0; k < 8; ++k)
            {
                const float out = (std::max)(std::hypot(x + dx * c.half, z + dz * c.half), std::hypot(x - dx * c.half, z - dz * c.half));
                if (out <= limit) break;
                x *= 0.85f; z *= 0.85f;
            }
            const float height = at(c.corner[2], 1) - at(c.corner[0], 1);
            const float leanAcross = 0.13f * height * (2.0f * random(c.plane, 4u) - 1.0f), leanAlong = 0.08f * height * (2.0f * random(c.plane, 5u) - 1.0f), twist = 0.12f * (2.0f * random(c.plane, 6u) - 1.0f);
            const bool mirrored = random(c.plane, 7u) < 0.5f;     // the picture of the grass turned round, left to right
            const float side = std::cos(c.yaw - front[c.plane]) < 0.0f ? -1.0f : 1.0f;
            const float oldX = std::cos(c.yaw), oldZ = std::sin(c.yaw);
            // where a corner was, along and across the old card, so that a card that leaned already goes on leaning
            const auto alongOf = [&](unsigned int from) { return (at(from, 0) - c.x) * oldX + (at(from, 2) - c.z) * oldZ; };
            const auto acrossOf = [&](unsigned int from) { return -(at(from, 0) - c.x) * oldZ + (at(from, 2) - c.z) * oldX; };
            for (unsigned int piece = 0; piece < pieces[i]; ++piece, ++written)
            {
                const unsigned int dice = 16u + 4u * (side < 0.0f ? pieces[i] - 1u - piece : piece);      // the front and the back of the same grass get the same piece at the same place
                const float begin = static_cast<float>(piece) / pieces[i], end = static_cast<float>(piece + 1u) / pieces[i], width = 2.0f * c.half / pieces[i];
                const float middle = alongOf(c.corner[0]) + 0.5f * (begin + end) * (alongOf(c.corner[1]) - alongOf(c.corner[0]));
                const float bend = pieces[i] > 1u ? 0.70f * (2.0f * random(c.plane, dice) - 1.0f) : 0.0f, bendX = std::cos(bend), bendZ = std::sin(bend);
                const float aside = pieces[i] > 1u ? 0.45f * width * (2.0f * random(c.plane, dice + 1u) - 1.0f) : 0.0f, onward = pieces[i] > 1u ? 0.20f * width * (2.0f * random(c.plane, dice + 2u) - 1.0f) : 0.0f;
                unsigned int place[4];
                for (int k = 0; k < 4; ++k)
                {
                    const float part = (k & 1) ? end : begin;
                    const unsigned int first = c.corner[k & 2], last = c.corner[(k & 2) | 1], from = part < 0.5f ? first : last;
                    float along = alongOf(first) + part * (alongOf(last) - alongOf(first)), across = acrossOf(first) + part * (acrossOf(last) - acrossOf(first));
                    if (pieces[i] > 1u)
                    {
                        const float out = along - middle;
                        along = middle + out * bendX - across * bendZ + side * onward;
                        across = out * bendZ + across * bendX + side * aside;
                    }
                    if (k >= 2) { across += side * leanAcross + along * twist; along += side * leanAlong; }
                    Vertex v;
                    v.x = middleX + x + along * dx - across * dz; v.y = at(first, 1) + part * (at(last, 1) - at(first, 1)); v.z = middleZ + z + along * dz + across * dx;
                    v.source = from; v.texture = first; v.textureEnd = last; v.along = mirrored ? 1.0f - part : part;
                    place[k] = inPlace ? from : 4 * written + k;
                    mesh.vertices[place[k]] = v;
                    shape.radius = (std::max)(shape.radius, std::sqrt(v.x * v.x + v.z * v.z));
                }
                for (int k = 0; k < 6; ++k)
                    for (int n = 0; n < 4; ++n)
                        if (indices[6 * i + k] == c.corner[n]) mesh.indices[6 * written + k] = static_cast<unsigned short>(place[n]);
            }
        }
    }
}

// The scatter: one point in each square of the net, 0..1 inside its square, moved apart from its neighbours. Repeats after kTile squares without a seam.
// A point never leaves its square: each square metre keeps its number of tufts, and no tuft gets into the next cell of the map.
struct Scatter { float x[kTile * kTile], z[kTile * kTile]; };
inline void makeScatter(Scatter& s)
{
    for (unsigned int i = 0; i < kTile * kTile; ++i) { s.x[i] = (hash(i, 1u, 2u, 3u) & 0xFFFFu) / 65535.0f; s.z[i] = (hash(i, 4u, 5u, 6u) & 0xFFFFu) / 65535.0f; }
    const float reach = 0.80f;      // squares. 1.07 would be the closest possible packing: that has rows again
    for (int round = 0; round < 60; ++round)
        for (unsigned int r = 0; r < kTile; ++r)
            for (unsigned int c = 0; c < kTile; ++c)
            {
                const unsigned int i = r * kTile + c;
                float px = 0.0f, pz = 0.0f;
                for (int dr = -2; dr <= 2; ++dr)
                    for (int dc = -2; dc <= 2; ++dc)
                    {
                        if (!dr && !dc) continue;
                        const unsigned int k = ((r + dr) & (kTile - 1u)) * kTile + ((c + dc) & (kTile - 1u));
                        const float x = s.x[i] - (s.x[k] + dc), z = s.z[i] - (s.z[k] + dr), d = std::sqrt(x * x + z * z);
                        if (d < reach && d > 1e-4f) { px += x / d * (reach - d); pz += z / d * (reach - d); }
                    }
                s.x[i] = (std::min)((std::max)(s.x[i] + 0.3f * px, 0.0f), 0.999f); s.z[i] = (std::min)((std::max)(s.z[i] + 0.3f * pz, 0.0f), 0.999f);
            }
}

} } } }
