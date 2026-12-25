// [CHOSEN, not recovered] openbf2.gfx.autoLod, see MeshSimplify.h. Joining of neighbour points, the cheapest first:
// a point moves onto one of its neighbours and the triangles between them go away.
//
// Words: a "corner" is a vertex of the buffer; a "point" is a place in space. Several corners share a point where the
// texture or the normal has a seam. A joining is allowed only if every corner of the point finds exactly one corner of the
// neighbour on its own side of the seam, so seams stay seams.

#include "Geom/MeshSimplify.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dice {
namespace hfe {
namespace geom {
namespace simplify {
namespace {

const unsigned int None = 0xFFFFFFFFu;

struct Vector
{
    float x, y, z;
};

inline Vector sub(const Vector& a, const Vector& b) { const Vector r = { a.x - b.x, a.y - b.y, a.z - b.z }; return r; }
inline float dot(const Vector& a, const Vector& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vector cross(const Vector& a, const Vector& b)
{
    const Vector r = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
    return r;
}
inline float length(const Vector& a) { return std::sqrt(dot(a, a)); }

// The sum of squared distances to planes, with weights.
struct Quadric
{
    double xx, yy, zz, xy, xz, yz, x, y, z, c, weight;

    void addPlane(const Vector& n, double d, double w)
    {
        xx += w * n.x * n.x; yy += w * n.y * n.y; zz += w * n.z * n.z;
        xy += w * n.x * n.y; xz += w * n.x * n.z; yz += w * n.y * n.z;
        x += w * n.x * d; y += w * n.y * d; z += w * n.z * d;
        c += w * d * d; weight += w;
    }
    void add(const Quadric& o)
    {
        xx += o.xx; yy += o.yy; zz += o.zz; xy += o.xy; xz += o.xz; yz += o.yz;
        x += o.x; y += o.y; z += o.z; c += o.c; weight += o.weight;
    }
    // The mean distance of `p` from the planes.
    float distance(const Vector& p) const
    {
        const double sum = p.x * (xx * p.x + 2.0 * (xy * p.y + xz * p.z + x)) + p.y * (yy * p.y + 2.0 * (yz * p.z + y))
                         + p.z * (zz * p.z + 2.0 * z) + c;
        return weight > 0.0 && sum > 0.0 ? static_cast<float>(std::sqrt(sum / weight)) : 0.0f;
    }
};

struct Candidate
{
    float cost;
    unsigned int from, to;
    bool operator<(const Candidate& o) const { return cost < o.cost || (cost == o.cost && from < o.from); }
};

unsigned int hashBytes(const unsigned char* bytes, unsigned int count)
{
    unsigned int h = 2166136261u;
    for (unsigned int i = 0; i < count; ++i)
        h = (h ^ bytes[i]) * 16777619u;
    h ^= h >> 15;
    return h;
}

// Gives equal keys of `keySize` bytes the number of the first of them.
void uniqueKeys(const std::vector<unsigned char>& keys, unsigned int keySize, unsigned int count, std::vector<unsigned int>& first)
{
    unsigned int slots = 16;
    while (slots < count * 2u)
        slots *= 2u;
    std::vector<unsigned int> table(slots, None);
    first.resize(count);
    for (unsigned int i = 0; i < count; ++i)
    {
        const unsigned char* const key = &keys[static_cast<std::size_t>(i) * keySize];
        unsigned int slot = hashBytes(key, keySize) & (slots - 1u);
        while (table[slot] != None && std::memcmp(&keys[static_cast<std::size_t>(table[slot]) * keySize], key, keySize) != 0)
            slot = (slot + 1u) & (slots - 1u);
        if (table[slot] == None)
            table[slot] = i;
        first[i] = table[slot];
    }
}

class Mesh
{
public:
    explicit Mesh(const Input& input);
    void run(unsigned int minTriangles, float maxError, std::vector<Level>& levels);

private:
    const unsigned char* vertex(unsigned int corner) const { return m_bytes + static_cast<std::size_t>(corner) * m_in.stride; }
    unsigned int pointOf(unsigned int corner) const { return m_point[corner]; }
    void buildNeighbours();
    void findBorders();
    void addPlanes();
    bool best(unsigned int point, Candidate& out);
    bool judge(unsigned int from, unsigned int to, float limit, float& cost);
    unsigned int partner(unsigned int corner, unsigned int to, bool& clash) const;
    void join(const Candidate& c);
    unsigned int pass(unsigned int target, float maxError);

    const Input m_in;
    const unsigned char* m_bytes;
    std::vector<unsigned int> m_corners;        // three a triangle
    std::vector<unsigned int> m_point;          // corner -> point (the number of its first corner)
    std::vector<Vector> m_place;                // by corner number
    std::vector<unsigned int> m_bone;           // by point
    std::vector<unsigned char> m_fixed;         // by point: 1 = never moves
    std::vector<unsigned char> m_border;        // by point: 1 = lies on an open edge
    std::vector<Quadric> m_quadrics;            // by point
    std::vector<float> m_carried;               // by point: the texture and normal error that joined points brought
    std::vector<unsigned int> m_first, m_list;  // by point: its triangles
    std::vector<unsigned char> m_touched;       // by point, in one pass
    std::vector<Candidate> m_known;             // by point: its best joining, as long as nothing beside it changed
    std::vector<unsigned char> m_state;         // by point: 0 = m_known is not right any more, 1 = right, 2 = no joining is allowed
    std::vector<unsigned int> m_seen;           // by point: the last stamp that met it
    unsigned int m_stamp;
    float m_error;
};

Mesh::Mesh(const Input& input) : m_in(input), m_bytes(static_cast<const unsigned char*>(input.vertices)), m_stamp(0u), m_error(0.0f)
{
    const unsigned int count = input.vertexCount;
    // Corners with the same bytes are one corner.
    std::vector<unsigned char> keys(static_cast<std::size_t>(count) * input.stride);
    if (!keys.empty())
        std::memcpy(&keys[0], m_bytes, keys.size());
    std::vector<unsigned int> same;
    uniqueKeys(keys, input.stride, count, same);

    m_place.resize(count);
    m_bone.assign(count, 0u);
    std::vector<unsigned char> places(static_cast<std::size_t>(count) * 16u, 0u);
    for (unsigned int i = 0; i < count; ++i)
    {
        std::memcpy(&m_place[i], vertex(i) + input.layout.position, 12);
        m_place[i].x += 0.0f; m_place[i].y += 0.0f; m_place[i].z += 0.0f;       // -0 is 0
        if (input.layout.bones != NoField)
            std::memcpy(&m_bone[i], vertex(i) + input.layout.bones, 4);
        std::memcpy(&places[i * 16u], &m_place[i], 12);
        std::memcpy(&places[i * 16u + 12u], &m_bone[i], 4);
    }
    uniqueKeys(places, 16u, count, m_point);

    m_fixed.assign(count, 0u);
    if (input.locked)
        for (unsigned int i = 0; i < count; ++i)
            if (input.locked[i])
                m_fixed[m_point[i]] = 1u;

    m_corners.reserve(input.indexCount);
    for (unsigned int i = 0; i + 2u < input.indexCount; i += 3u)
    {
        unsigned int c[3];
        bool good = true;
        for (int k = 0; k < 3; ++k)
        {
            c[k] = input.indices[i + k];
            if (c[k] >= count) { good = false; break; }
            c[k] = same[c[k]];
        }
        if (!good)
            continue;
        const unsigned int a = m_point[c[0]], b = m_point[c[1]], d = m_point[c[2]];
        if (a == b || b == d || a == d)
            continue;                                       // it covers no pixel
        m_corners.insert(m_corners.end(), c, c + 3);
    }
    m_carried.assign(count, 0.0f);
    m_border.assign(count, 0u);
    m_known.resize(count);
    m_seen.assign(count, 0u);
    m_state.assign(count, 0u);
    buildNeighbours();
    findBorders();
    addPlanes();
}

void Mesh::buildNeighbours()
{
    m_first.assign(m_in.vertexCount + 1u, 0u);
    m_list.resize(m_corners.size());
    for (std::size_t i = 0; i < m_corners.size(); ++i)
        ++m_first[pointOf(m_corners[i]) + 1u];
    for (unsigned int i = 0; i < m_in.vertexCount; ++i)
        m_first[i + 1u] += m_first[i];
    std::vector<unsigned int> next(m_first.begin(), m_first.end() - 1);
    for (std::size_t i = 0; i < m_corners.size(); ++i)
        m_list[next[pointOf(m_corners[i])]++] = static_cast<unsigned int>(i / 3u);
}

// An edge with one triangle is open; a point of an edge with three or more never moves.
void Mesh::findBorders()
{
    std::fill(m_border.begin(), m_border.end(), static_cast<unsigned char>(0));
    std::vector<std::pair<unsigned int, unsigned int> > around;     // neighbour, how many triangles
    for (unsigned int p = 0; p < m_in.vertexCount; ++p)
    {
        around.clear();
        for (unsigned int i = m_first[p]; i < m_first[p + 1u]; ++i)
            for (int k = 0; k < 3; ++k)
            {
                const unsigned int q = pointOf(m_corners[m_list[i] * 3u + k]);
                if (q == p)
                    continue;
                std::size_t at = 0;
                while (at < around.size() && around[at].first != q)
                    ++at;
                if (at == around.size())
                    around.push_back(std::make_pair(q, 0u));
                ++around[at].second;
            }
        unsigned int open = 0;
        for (std::size_t i = 0; i < around.size(); ++i)
        {
            if (around[i].second == 1u)
                ++open;
            else if (around[i].second > 2u)
                m_fixed[p] = 1u;
        }
        if (open)
            m_border[p] = 1u;
        if (open > 2u)
            m_fixed[p] = 1u;                                // two sheets meet in this point
    }
}

void Mesh::addPlanes()
{
    const Quadric zero = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    m_quadrics.assign(m_in.vertexCount, zero);
    for (std::size_t t = 0; t < m_corners.size(); t += 3u)
    {
        unsigned int p[3];
        for (int k = 0; k < 3; ++k)
            p[k] = pointOf(m_corners[t + k]);
        Vector n = cross(sub(m_place[p[1]], m_place[p[0]]), sub(m_place[p[2]], m_place[p[0]]));
        const float area = length(n);
        if (area <= 0.0f)
            continue;
        n.x /= area; n.y /= area; n.z /= area;
        for (int k = 0; k < 3; ++k)
            m_quadrics[p[k]].addPlane(n, -static_cast<double>(dot(n, m_place[p[0]])), area);
        // An open edge gets a plane that stands on it, so the outline keeps its shape.
        for (int k = 0; k < 3; ++k)
        {
            const unsigned int a = p[k], b = p[(k + 1) % 3];
            if (!m_border[a] || !m_border[b])
                continue;
            unsigned int uses = 0;
            for (unsigned int i = m_first[a]; i < m_first[a + 1u]; ++i)
                for (int c = 0; c < 3; ++c)
                    uses += pointOf(m_corners[m_list[i] * 3u + c]) == b;
            if (uses != 1u)
                continue;
            const Vector edge = sub(m_place[b], m_place[a]);
            Vector side = cross(edge, n);
            const float size = length(side);
            if (size <= 0.0f)
                continue;
            side.x /= size; side.y /= size; side.z /= size;
            const double w = 4.0 * dot(edge, edge);
            m_quadrics[a].addPlane(side, -static_cast<double>(dot(side, m_place[a])), w);
            m_quadrics[b].addPlane(side, -static_cast<double>(dot(side, m_place[a])), w);
        }
    }
}

// The corner of the point `to` that shares an edge with `corner`; None = no such edge.
unsigned int Mesh::partner(unsigned int corner, unsigned int to, bool& clash) const
{
    const unsigned int from = pointOf(corner);
    unsigned int found = None;
    for (unsigned int i = m_first[from]; i < m_first[from + 1u]; ++i)
    {
        const unsigned int* const c = &m_corners[m_list[i] * 3u];
        if (c[0] != corner && c[1] != corner && c[2] != corner)
            continue;
        for (int k = 0; k < 3; ++k)
            if (pointOf(c[k]) == to)
            {
                if (found != None && found != c[k])
                    clash = true;
                found = c[k];
            }
    }
    return found;
}

// The nearest place on a triangle, as the shares of its three corners.
void nearest(const Vector& p, const Vector& a, const Vector& b, const Vector& c, float share[3])
{
    const Vector ab = sub(b, a), ac = sub(c, a), ap = sub(p, a);
    const float d1 = dot(ab, ap), d2 = dot(ac, ap);
    share[0] = share[1] = share[2] = 0.0f;
    if (d1 <= 0.0f && d2 <= 0.0f) { share[0] = 1.0f; return; }
    const Vector bp = sub(p, b);
    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) { share[1] = 1.0f; return; }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f)
    {
        const float v = d1 - d3 > 0.0f ? d1 / (d1 - d3) : 0.0f;
        share[0] = 1.0f - v; share[1] = v; return;
    }
    const Vector cp = sub(p, c);
    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) { share[2] = 1.0f; return; }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f)
    {
        const float w = d2 - d6 > 0.0f ? d2 / (d2 - d6) : 0.0f;
        share[0] = 1.0f - w; share[2] = w; return;
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f)
    {
        const float sum = (d4 - d3) + (d5 - d6);
        const float w = sum > 0.0f ? (d4 - d3) / sum : 0.0f;
        share[1] = 1.0f - w; share[2] = w; return;
    }
    const float sum = va + vb + vc;
    if (sum <= 0.0f) { share[0] = 1.0f; return; }
    share[1] = vb / sum; share[2] = vc / sum; share[0] = 1.0f - share[1] - share[2];
}

// What it costs to move the point `from` onto `to`; false = not allowed, or certain to cost `limit` or more.
bool Mesh::judge(unsigned int from, unsigned int to, float limit, float& cost)
{
    if (m_bone[from] != m_bone[to])
        return false;
    // Along an open edge a point moves only along that edge.
    unsigned int shared = 0;
    unsigned int thirds[2] = { None, None };
    for (unsigned int i = m_first[from]; i < m_first[from + 1u]; ++i)
    {
        const unsigned int* const c = &m_corners[m_list[i] * 3u];
        bool has = false;
        unsigned int third = None;
        for (int k = 0; k < 3; ++k)
        {
            const unsigned int p = pointOf(c[k]);
            if (p == to) has = true;
            else if (p != from) third = p;
        }
        if (has)
        {
            if (shared < 2u)
                thirds[shared] = third;
            ++shared;
        }
    }
    if (shared == 0u || shared > 2u || (m_border[from] && shared != 1u) || (shared == 1u && !m_border[from]))
        return false;
    // If both points have another neighbour in common, two sheets would fall together.
    ++m_stamp;
    for (unsigned int i = m_first[to]; i < m_first[to + 1u]; ++i)
        for (int k = 0; k < 3; ++k)
            m_seen[pointOf(m_corners[m_list[i] * 3u + k])] = m_stamp;
    for (unsigned int i = m_first[from]; i < m_first[from + 1u]; ++i)
        for (int k = 0; k < 3; ++k)
        {
            const unsigned int p = pointOf(m_corners[m_list[i] * 3u + k]);
            if (p != from && p != to && p != thirds[0] && p != thirds[1] && m_seen[p] == m_stamp)
                return false;
        }

    const Vector& oldPlace = m_place[from];
    const Vector& newPlace = m_place[to];
    float distance = m_quadrics[from].distance(newPlace);
    if ((std::max)(distance, m_carried[from]) >= limit)
        return false;
    float look = 0.0f;
    const float reach = length(sub(newPlace, oldPlace));

    // Every corner of the point: its partner, and how the picture changes at its old place.
    unsigned int done[16];
    unsigned int doneCount = 0;
    for (unsigned int i = m_first[from]; i < m_first[from + 1u]; ++i)
    {
        const unsigned int* const c = &m_corners[m_list[i] * 3u];
        const int at = pointOf(c[0]) == from ? 0 : pointOf(c[1]) == from ? 1 : 2;
        const unsigned int corner = c[at];
        unsigned int k = 0;
        while (k < doneCount && done[k] != corner)
            ++k;
        if (k < doneCount)
            continue;
        if (doneCount == 16u)
            return false;
        done[doneCount++] = corner;

        bool clash = false;
        const unsigned int other = partner(corner, to, clash);
        if (other == None || clash)
            return false;

        float nearestSquare = 3.4e38f;
        float share[3] = { 1.0f, 0.0f, 0.0f };
        unsigned int tri[3] = { other, other, other };
        for (unsigned int j = m_first[from]; j < m_first[from + 1u]; ++j)
        {
            const unsigned int* const t = &m_corners[m_list[j] * 3u];
            const int own = t[0] == corner ? 0 : t[1] == corner ? 1 : t[2] == corner ? 2 : -1;
            if (own < 0)
                continue;
            const unsigned int b = t[(own + 1) % 3], d = t[(own + 2) % 3];
            if (pointOf(b) == to || pointOf(d) == to)
                continue;                                               // this one goes away
            const Vector& pb = m_place[pointOf(b)];
            const Vector& pd = m_place[pointOf(d)];
            const Vector before = cross(sub(pb, oldPlace), sub(pd, oldPlace));
            const Vector after = cross(sub(pb, newPlace), sub(pd, newPlace));
            const float sizes = length(before) * length(after);
            if (length(after) <= 1.0e-12f || dot(before, after) < 0.25f * sizes)
                return false;                                           // it would turn over
            float s[3];
            nearest(oldPlace, newPlace, pb, pd, s);
            const Vector on = { s[0] * newPlace.x + s[1] * pb.x + s[2] * pd.x, s[0] * newPlace.y + s[1] * pb.y + s[2] * pd.y,
                                s[0] * newPlace.z + s[1] * pb.z + s[2] * pd.z };
            const Vector off = sub(oldPlace, on);
            const float square = dot(off, off);
            if (square < nearestSquare)
            {
                nearestSquare = square;
                std::memcpy(share, s, sizeof(share));
                tri[0] = other; tri[1] = b; tri[2] = d;
            }
        }
        if (nearestSquare < 3.0e38f)
            distance = (std::max)(distance, std::sqrt(nearestSquare));

        const unsigned char* const mine = vertex(corner);
        const unsigned char* const three[3] = { vertex(tri[0]), vertex(tri[1]), vertex(tri[2]) };
        if (m_in.layout.normal != NoField)
        {
            float n[3], sum[3] = { 0.0f, 0.0f, 0.0f };
            std::memcpy(n, mine + m_in.layout.normal, 12);
            for (int v = 0; v < 3; ++v)
            {
                float o[3];
                std::memcpy(o, three[v] + m_in.layout.normal, 12);
                for (int a = 0; a < 3; ++a)
                    sum[a] += share[v] * o[a];
            }
            const float size = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
            const float scale = size > 1.0e-6f ? 1.0f / size : 0.0f;
            const float dx = n[0] - sum[0] * scale, dy = n[1] - sum[1] * scale, dz = n[2] - sum[2] * scale;
            look = (std::max)(look, 0.5f * reach * std::sqrt(dx * dx + dy * dy + dz * dz));
        }
        for (int s = 0; s < m_in.layout.uvCount; ++s)
        {
            float uv[2], o[3][2];
            std::memcpy(uv, mine + m_in.layout.uv[s], 8);
            for (int v = 0; v < 3; ++v)
                std::memcpy(o[v], three[v] + m_in.layout.uv[s], 8);
            const float du = uv[0] - (share[0] * o[0][0] + share[1] * o[1][0] + share[2] * o[2][0]);
            const float dv = uv[1] - (share[0] * o[0][1] + share[1] * o[1][1] + share[2] * o[2][1]);
            const float shift = std::sqrt(du * du + dv * dv);
            if (shift <= 1.0e-7f)
                continue;
            // From texture units to object units, by the edge that goes away.
            float q[2];
            std::memcpy(q, vertex(other) + m_in.layout.uv[s], 8);
            const float span = std::sqrt((q[0] - uv[0]) * (q[0] - uv[0]) + (q[1] - uv[1]) * (q[1] - uv[1]));
            look = (std::max)(look, (std::min)(reach, span > 1.0e-7f ? shift * reach / span : reach));
        }
        for (int w = 0; w < m_in.layout.weightCount; ++w)
        {
            float own, o[3];
            std::memcpy(&own, mine + m_in.layout.weights + 4 * w, 4);
            for (int v = 0; v < 3; ++v)
                std::memcpy(&o[v], three[v] + m_in.layout.weights + 4 * w, 4);
            // A bone moves its points by about 0.2 m against the next bone.
            look = (std::max)(look, 0.2f * std::fabs(own - (share[0] * o[0] + share[1] * o[1] + share[2] * o[2])));
        }
    }
    cost = (std::max)(distance, look + m_carried[from]);
    return true;
}

bool Mesh::best(unsigned int point, Candidate& out)
{
    if (m_fixed[point] || m_first[point] == m_first[point + 1u])
        return false;
    // The two neighbours that the planes like best are judged in full.
    unsigned int pick[3] = { None, None, None };
    float price[3] = { 3.4e38f, 3.4e38f, 3.4e38f };
    for (unsigned int i = m_first[point]; i < m_first[point + 1u]; ++i)
        for (int k = 0; k < 3; ++k)
        {
            const unsigned int q = pointOf(m_corners[m_list[i] * 3u + k]);
            if (q == point || q == pick[0] || q == pick[1] || q == pick[2] || (m_border[point] && !m_border[q]))
                continue;
            const Vector way = sub(m_place[q], m_place[point]);
            const float guess = m_quadrics[point].distance(m_place[q]) + 0.01f * length(way);
            int at = 3;
            while (at > 0 && guess < price[at - 1])
                --at;
            for (int m = 2; m > at; --m)
            {
                price[m] = price[m - 1]; pick[m] = pick[m - 1];
            }
            if (at < 3)
            {
                price[at] = guess; pick[at] = q;
            }
        }
    bool found = false;
    for (int k = 0; k < 3; ++k)
    {
        float cost;
        if (pick[k] == None || !judge(point, pick[k], found ? out.cost : 3.4e38f, cost))
            continue;
        if (!found || cost < out.cost)
        {
            out.cost = cost; out.from = point; out.to = pick[k];
            found = true;
        }
    }
    return found;
}

void Mesh::join(const Candidate& c)
{
    // The partners first: the triangles change below.
    unsigned int corner[16], other[16];
    unsigned int count = 0;
    for (unsigned int i = m_first[c.from]; i < m_first[c.from + 1u]; ++i)
        for (int k = 0; k < 3; ++k)
        {
            const unsigned int own = m_corners[m_list[i] * 3u + k];
            if (pointOf(own) != c.from)
                continue;
            unsigned int at = 0;
            while (at < count && corner[at] != own)
                ++at;
            if (at == count)
            {
                bool clash = false;
                corner[count] = own;
                other[count++] = partner(own, c.to, clash);
            }
        }
    for (unsigned int i = m_first[c.from]; i < m_first[c.from + 1u]; ++i)
        for (int k = 0; k < 3; ++k)
        {
            unsigned int& own = m_corners[m_list[i] * 3u + k];
            for (unsigned int at = 0; at < count; ++at)
                if (own == corner[at])
                {
                    own = other[at];
                    break;
                }
        }
    m_quadrics[c.to].add(m_quadrics[c.from]);
    m_carried[c.to] = (std::max)(m_carried[c.to], c.cost);
    m_error = (std::max)(m_error, c.cost);
}

// Joins points that do not touch each other until `target` triangles are left. Returns the number of joined points.
unsigned int Mesh::pass(unsigned int target, float maxError)
{
    std::vector<Candidate> candidates;
    for (unsigned int p = 0; p < m_in.vertexCount; ++p)
    {
        if (m_first[p] == m_first[p + 1u])
            continue;
        if (!m_state[p])
            m_state[p] = best(p, m_known[p]) ? 1u : 2u;
        if (m_state[p] == 1u && m_known[p].cost <= maxError)
            candidates.push_back(m_known[p]);
    }
    std::sort(candidates.begin(), candidates.end());
    const unsigned int triangles = static_cast<unsigned int>(m_corners.size() / 3u);
    const unsigned int wanted = triangles > target ? (triangles - target + 1u) / 2u : 0u;
    // Not much dearer than the cheapest ones that would do: the next pass knows the new neighbours.
    float limit = maxError;
    if (wanted < candidates.size())
        limit = (std::min)(limit, 1.5f * candidates[wanted].cost + 1.0e-6f);

    m_touched.assign(m_in.vertexCount, 0u);
    unsigned int joined = 0;
    for (std::size_t i = 0; i < candidates.size() && joined < wanted; ++i)
    {
        const Candidate& c = candidates[i];
        if (c.cost > limit)
            break;
        bool free = !m_touched[c.from] && !m_touched[c.to];
        for (unsigned int j = m_first[c.from]; free && j < m_first[c.from + 1u]; ++j)
            for (int k = 0; k < 3; ++k)
                if (m_touched[pointOf(m_corners[m_list[j] * 3u + k])])
                    free = false;
        if (!free)
            continue;
        for (unsigned int j = m_first[c.from]; j < m_first[c.from + 1u]; ++j)
            for (int k = 0; k < 3; ++k)
                m_touched[pointOf(m_corners[m_list[j] * 3u + k])] = 1u;
        join(c);
        ++joined;
    }
    if (!joined)
        return 0;
    std::size_t kept = 0;
    for (std::size_t t = 0; t < m_corners.size(); t += 3u)
    {
        const unsigned int a = pointOf(m_corners[t]), b = pointOf(m_corners[t + 1u]), d = pointOf(m_corners[t + 2u]);
        if (a == b || b == d || a == d)
            continue;
        for (int k = 0; k < 3; ++k)
            m_corners[kept + k] = m_corners[t + k];
        kept += 3u;
    }
    m_corners.resize(kept);
    buildNeighbours();
    findBorders();
    // What a point may do depends on its triangles and on those of its neighbours.
    for (std::size_t t = 0; t < m_corners.size(); t += 3u)
    {
        const unsigned int p[3] = { pointOf(m_corners[t]), pointOf(m_corners[t + 1u]), pointOf(m_corners[t + 2u]) };
        if (m_touched[p[0]] || m_touched[p[1]] || m_touched[p[2]])
            m_state[p[0]] = m_state[p[1]] = m_state[p[2]] = 0u;
    }
    return joined;
}

void Mesh::run(unsigned int minTriangles, float maxError, std::vector<Level>& levels)
{
    unsigned int last = m_in.indexCount / 3u;
    unsigned int target = last / 2u;
    while (last >= 2u * minTriangles)
    {
        for (int guard = 0; guard < 64 && m_corners.size() / 3u > target; ++guard)
            if (pass(target, maxError) * 200u < m_corners.size() / 3u)
                break;                                      // hardly anything can still go
        const unsigned int now = static_cast<unsigned int>(m_corners.size() / 3u);
        if (now == 0u || now > last - last / 5u)
            break;
        levels.push_back(Level());
        Level& level = levels.back();
        level.error = m_error;
        level.indices.resize(m_corners.size());
        for (std::size_t i = 0; i < m_corners.size(); ++i)
            level.indices[i] = static_cast<unsigned short>(m_corners[i]);
        last = now;
        target = now / 2u;
    }
}

} // namespace

void makeLevels(const Input& input, unsigned int minTriangles, float maxError, std::vector<Level>& levels)
{
    levels.clear();
    if (!input.vertices || !input.indices || !input.vertexCount || input.vertexCount > 65536u || input.indexCount < 3u)
        return;
    Mesh mesh(input);
    mesh.run(minTriangles ? minTriangles : 1u, maxError, levels);
}

} // namespace simplify
} // namespace geom
} // namespace hfe
} // namespace dice
