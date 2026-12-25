// [CHOSEN, not recovered] The part of openbf2.gfx.hideCovered that is only arithmetic. See HiddenObjects.h.
#ifdef BF2_IMAGE_RENDDX9

#include "HiddenObjects.h"
#include "../Platform/Gfx11/DepthPicture.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#if defined(_M_X64) || defined(_M_IX86) || defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace dice {
namespace hfe {
namespace geom {
namespace hidden {
namespace {

const float kOpen = std::numeric_limits<float>::infinity();

bool invert(const float in[16], double out[16])
{
    double a[4][8];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 8; ++c)
            a[r][c] = c < 4 ? in[r * 4 + c] : (c - 4 == r ? 1.0 : 0.0);
    for (int c = 0; c < 4; ++c)
    {
        int best = c;
        for (int r = c + 1; r < 4; ++r)
            if (std::fabs(a[r][c]) > std::fabs(a[best][c]))
                best = r;
        if (!(std::fabs(a[best][c]) > 1.0e-12))
            return false;
        for (int k = 0; k < 8; ++k)
            std::swap(a[c][k], a[best][k]);
        const double scale = 1.0 / a[c][c];
        for (int k = 0; k < 8; ++k)
            a[c][k] *= scale;
        for (int r = 0; r < 4; ++r)
        {
            if (r == c)
                continue;
            const double f = a[r][c];
            for (int k = 0; k < 8; ++k)
                a[r][k] -= f * a[c][k];
        }
    }
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            out[r * 4 + c] = a[r][c + 4];
    return true;
}

// The squares that a cloud of points touches, and its nearest distance. False: a point stands beside or behind the camera.
struct Area { float left, right, top, bottom, nearest; };
bool areaOf(const float (*points)[3], unsigned int count, const float m[16], Area& out)
{
    out.left = out.top = out.nearest = kOpen;
    out.right = out.bottom = -kOpen;
    for (unsigned int i = 0; i < count; ++i)
    {
        const __m128 clip = _mm_add_ps(
            _mm_add_ps(_mm_mul_ps(_mm_set1_ps(points[i][0]), _mm_loadu_ps(m)), _mm_mul_ps(_mm_set1_ps(points[i][1]), _mm_loadu_ps(m + 4))),
            _mm_add_ps(_mm_mul_ps(_mm_set1_ps(points[i][2]), _mm_loadu_ps(m + 8)), _mm_loadu_ps(m + 12)));
        float c[4];
        _mm_storeu_ps(c, clip);
        if (!(c[3] > 0.05f))
            return false;
        const float x = c[0] / c[3], y = c[1] / c[3];
        out.left = (std::min)(out.left, x);
        out.right = (std::max)(out.right, x);
        out.top = (std::min)(out.top, -y);
        out.bottom = (std::max)(out.bottom, -y);
        out.nearest = (std::min)(out.nearest, c[3]);
    }
    return true;
}

// From -1..1 to squares, both ends inside 0..count-1. False: outside the picture.
bool range(float low, float high, unsigned int count, int& first, int& last)
{
    if (!(high >= -1.0f && low <= 1.0f))
        return false;
    first = (std::max)(0, static_cast<int>(std::floor(((std::max)(low, -1.0f) * 0.5f + 0.5f) * count)));
    last = (std::min)(static_cast<int>(count) - 1, static_cast<int>(std::floor(((std::min)(high, 1.0f) * 0.5f + 0.5f) * count)));
    return first <= last;
}

} // namespace

void Cover::forget()
{
    m_picture.reset();
    m_valid = false;
}

// A new picture: turns the depths round (1 - depth is exact and keeps the far distances apart), and opens the squares in which something that moves can be seen.
void Cover::take(const std::vector<Sphere>& moving)
{
    const bf2gfx11::DepthPicture& p = *m_picture;
    m_across = p.across;
    m_down = p.down;
    const std::size_t count = static_cast<std::size_t>(m_across) * m_down;
    m_left.resize(count + 4);
    // What is nearer than this covers nothing: a wall in front of the eye is gone after a small step, and the near plane may have cut it.
    const double veryNear = 0.75;
    for (std::size_t i = 0; i < count; ++i)
    {
        m_left[i] = (std::max)(0.0f, 1.0f - p.depths[i * 2 + 1]);
        const double cx = (i % m_across + 0.5) * 2.0 / m_across - 1.0, cy = 1.0 - (i / m_across + 0.5) * 2.0 / m_down;
        if ((cx * m_back[3] + cy * m_back[7] + m_back[11] + m_back[15] - m_left[i] * m_back[11]) * veryNear > 1.0)
            m_left[i] = 0.0f;
    }
    std::fill(m_left.begin() + count, m_left.end(), 0.0f);

    for (std::size_t s = 0; s < moving.size(); ++s)
    {
        const Sphere& thing = moving[s];
        float corners[8][3];
        for (int c = 0; c < 8; ++c)
        {
            corners[c][0] = thing.x + (c & 1 ? thing.radius : -thing.radius);
            corners[c][1] = thing.y + (c & 2 ? thing.radius : -thing.radius);
            corners[c][2] = thing.z + (c & 4 ? thing.radius : -thing.radius);
        }
        const float* const m = p.worldToClip;
        const float distance = thing.x * m[3] + thing.y * m[7] + thing.z * m[11] + m[15];
        if (distance < -thing.radius)
            continue;
        Area area;
        int x0 = 0, x1 = static_cast<int>(m_across) - 1, y0 = 0, y1 = static_cast<int>(m_down) - 1;
        if (areaOf(corners, 8, m, area) && (!range(area.left, area.right, m_across, x0, x1) || !range(area.top, area.bottom, m_down, y0, y1)))
            continue;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
            {
                const std::size_t i = static_cast<std::size_t>(y) * m_across + x;
                const double cx = (x + 0.5) * 2.0 / m_across - 1.0, cy = 1.0 - (y + 0.5) * 2.0 / m_down;
                const double base = cx * m_back[3] + cy * m_back[7] + m_back[11] + m_back[15];
                // 1 / distance of the nearest and the farthest pixel in the square
                const double nearest = base - (1.0 - p.depths[i * 2]) * m_back[11], farthest = base - (1.0 - p.depths[i * 2 + 1]) * m_back[11];
                const bool behind = nearest * (static_cast<double>(distance) + thing.radius) < 1.0;     // all pixels are farther away than the thing
                const bool before = farthest * (static_cast<double>(distance) - thing.radius) > 1.0;    // all are nearer
                if (!behind && !before)
                    m_left[i] = 0.0f;
            }
    }
}

#if defined(_M_X64) || defined(_M_IX86) || defined(__SSE2__)
bool Cover::see(const std::shared_ptr<const bf2gfx11::DepthPicture>& picture, const std::vector<Sphere>& moving, const float worldToClip[16])
{
    m_valid = false;
    if (!picture || picture->across < 4 || picture->down < 4 || picture->depths.size() < static_cast<std::size_t>(picture->across) * picture->down * 2)
        return false;
    if (!(std::fabs(worldToClip[3]) + std::fabs(worldToClip[7]) + std::fabs(worldToClip[11]) > 0.5f))
        return false;                                              // no perspective: the distance does not stand in w
    if (picture != m_picture)
    {
        if (!invert(picture->worldToClip, m_back))
            return false;
        m_picture = picture;
        take(moving);
    }
    std::memcpy(m_view, worldToClip, sizeof m_view);

    // [x, y, 1 - left, 1] of the picture times `m_back` is the point in the world over its old distance; times the new camera it is the new clip position over the old distance.
    double both[16];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
        {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k)
                sum += m_back[r * 4 + k] * worldToClip[k * 4 + c];
            both[r * 4 + c] = sum;
        }

    m_stride = m_across + 2 * Border;
    const unsigned int rows = m_down + 2 * Border;
    const std::size_t cells = static_cast<std::size_t>(m_stride) * rows;
    // One row and one column more at the start: the corner of a square can lie outside while the rest of it is inside.
    const unsigned int wide = m_stride + 1;
    m_fallen.assign(static_cast<std::size_t>(wide) * (rows + 1) + 4, -1.0f);       // -1 = nothing fell here
    m_spread.resize(cells + 8);
    m_nearer.resize(cells + 8);

    const float width = static_cast<float>(m_across), height = static_cast<float>(m_down);
    const __m128 four = _mm_setr_ps(0.5f, 1.5f, 2.5f, 3.5f), zero = _mm_setzero_ps(), half = _mm_set1_ps(0.5f);
    const __m128 step = _mm_set1_ps(2.0f / width), one = _mm_set1_ps(1.0f);
    const __m128 xx = _mm_set1_ps(static_cast<float>(both[0])), xy = _mm_set1_ps(static_cast<float>(both[1])), xw = _mm_set1_ps(static_cast<float>(both[3])), xh = _mm_set1_ps(static_cast<float>(m_back[3]));
    const __m128 zx = _mm_set1_ps(static_cast<float>(both[8])), zy = _mm_set1_ps(static_cast<float>(both[9])), zw = _mm_set1_ps(static_cast<float>(both[11])), zh = _mm_set1_ps(static_cast<float>(m_back[11]));
    const __m128 highest = _mm_set1_ps(100000.0f);
    // Where the squares of this row and of the one above went, compared with a point at the horizon in the same direction, and how far away they are: for the edges that come apart.
    // A camera that only turns stretches the picture, but it opens no edge; the comparison takes that out.
    const std::size_t line = m_across + 8;
    m_lines.assign(line * 10, 0.0f);
    float* now[5];                                                 // 0, 1 = place, 2 = distance, 3, 4 = how far it lies from the point at the horizon
    float* up[5];
    for (int i = 0; i < 5; ++i)
    {
        now[i] = &m_lines[line * i + 1];
        up[i] = &m_lines[line * (i + 5) + 1];
    }
    for (unsigned int y = 0; y < m_down; ++y)
    {
        const double cy = 1.0 - (y + 0.5) * 2.0 / m_down;
        const __m128 rx = _mm_set1_ps(static_cast<float>(cy * both[4] + both[8] + both[12]));
        const __m128 ry = _mm_set1_ps(static_cast<float>(cy * both[5] + both[9] + both[13]));
        const __m128 rw = _mm_set1_ps(static_cast<float>(cy * both[7] + both[11] + both[15]));
        const __m128 rh = _mm_set1_ps(static_cast<float>(cy * m_back[7] + m_back[11] + m_back[15]));
        const float* const left = &m_left[static_cast<std::size_t>(y) * m_across];
        for (unsigned int x = 0; x < m_across; x += 4)
        {
            const __m128 cx = _mm_sub_ps(_mm_mul_ps(_mm_add_ps(_mm_set1_ps(static_cast<float>(x)), four), step), one);
            const __m128 e = _mm_loadu_ps(left + x);
            const __m128 hx = _mm_add_ps(_mm_mul_ps(cx, xx), rx), hy = _mm_add_ps(_mm_mul_ps(cx, xy), ry), hw = _mm_add_ps(_mm_mul_ps(cx, xw), rw);
            const __m128 px = _mm_sub_ps(hx, _mm_mul_ps(e, zx));
            const __m128 py = _mm_sub_ps(hy, _mm_mul_ps(e, zy));
            const __m128 pw = _mm_sub_ps(hw, _mm_mul_ps(e, zw));
            const __m128 ph = _mm_max_ps(_mm_sub_ps(_mm_add_ps(_mm_mul_ps(cx, xh), rh), _mm_mul_ps(e, zh)), zero);     // 1 / old distance; 0 = open
            const __m128 front = _mm_cmpgt_ps(pw, _mm_mul_ps(ph, _mm_set1_ps(0.01f)));
            const int in = _mm_movemask_ps(_mm_and_ps(front, _mm_cmpgt_ps(pw, zero)));
            if (!in)
            {
                _mm_storeu_ps(now[2] + x, zero);
                continue;
            }
            const __m128 inverse = _mm_div_ps(one, pw);
            // the middle of the square in squares of the new picture, 0 = the middle of the first
            const __m128 nx = _mm_sub_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(_mm_mul_ps(px, inverse), half), half), _mm_set1_ps(width)), half);
            const __m128 ny = _mm_sub_ps(_mm_mul_ps(_mm_sub_ps(half, _mm_mul_ps(_mm_mul_ps(py, inverse), half)), _mm_set1_ps(height)), half);
            const __m128 nothing = _mm_cmple_ps(e, zero);
            const __m128 distance = _mm_or_ps(_mm_andnot_ps(nothing, _mm_div_ps(pw, _mm_max_ps(ph, _mm_set1_ps(1.0e-12f)))), _mm_and_ps(nothing, _mm_set1_ps(kOpen)));
            // The square lies over up to four of the new ones; here it falls into the upper left one of them, the other three follow below. A fiftieth is rounding.
            alignas(16) int column[4], row[4];
            alignas(16) float value[4];
            const __m128 round = _mm_set1_ps(1000.02f + Border + 1);
            _mm_store_si128(reinterpret_cast<__m128i*>(column), _mm_sub_epi32(_mm_cvttps_epi32(_mm_min_ps(_mm_max_ps(_mm_add_ps(nx, round), zero), highest)), _mm_set1_epi32(1000)));
            _mm_store_si128(reinterpret_cast<__m128i*>(row), _mm_sub_epi32(_mm_cvttps_epi32(_mm_min_ps(_mm_max_ps(_mm_add_ps(ny, round), zero), highest)), _mm_set1_epi32(1000)));
            _mm_store_ps(value, distance);
            _mm_storeu_ps(now[0] + x, nx);
            _mm_storeu_ps(now[1] + x, ny);
            _mm_storeu_ps(now[2] + x, _mm_and_ps(distance, front));
            // px / pw - hx / hw, written so that the small difference is not lost
            const __m128 both4 = _mm_mul_ps(inverse, _mm_div_ps(e, _mm_max_ps(hw, _mm_set1_ps(1.0e-6f))));
            _mm_storeu_ps(now[3] + x, _mm_mul_ps(_mm_mul_ps(_mm_sub_ps(_mm_mul_ps(hx, zw), _mm_mul_ps(zx, hw)), both4), _mm_set1_ps(width * 0.5f)));
            _mm_storeu_ps(now[4] + x, _mm_mul_ps(_mm_mul_ps(_mm_sub_ps(_mm_mul_ps(zy, hw), _mm_mul_ps(hy, zw)), both4), _mm_set1_ps(height * 0.5f)));
            for (unsigned int k = 0; k < 4 && x + k < m_across; ++k)
                if ((in & (1 << k)) && static_cast<unsigned int>(column[k]) < wide && static_cast<unsigned int>(row[k]) <= rows)
                {
                    float& cell = m_fallen[static_cast<std::size_t>(row[k]) * wide + column[k]];
                    cell = (std::max)(cell, value[k]);
                }
        }
        // Two neighbours at different distances that move apart: between them the new camera looks past the edge of the nearer one, at something the old camera did not see. A gap of less than one
        // square would be filled by both of them, so it is opened here. A tenth of a square is one or two pixels.
        const __m128 apart = _mm_set1_ps(0.1f), other = _mm_set1_ps(1.05f);
        for (int side = 0; side < 2; ++side)                       // 0 = the neighbour to the left, 1 = above
        {
            if (side && !y)
                break;
            const float* const* const then = side ? up : now;
            const int shift = side ? 0 : -1;
            for (unsigned int x = 0; x < m_across; x += 4)
            {
                const __m128 a = _mm_loadu_ps(then[3 + side] + x + shift), b = _mm_loadu_ps(now[3 + side] + x);
                const __m128 da = _mm_loadu_ps(then[2] + x + shift), db = _mm_loadu_ps(now[2] + x);
                const __m128 near4 = _mm_min_ps(da, db), far4 = _mm_max_ps(da, db);
                const int torn = _mm_movemask_ps(_mm_and_ps(_mm_cmpgt_ps(_mm_sub_ps(b, a), apart), _mm_and_ps(_mm_cmpgt_ps(near4, zero), _mm_cmpgt_ps(far4, _mm_mul_ps(near4, other)))));
                for (unsigned int k = 0; torn && k < 4 && x + k < m_across; ++k)
                {
                    if (!(torn & (1 << k)) || (!side && x + k == 0))
                        continue;
                    const int i = static_cast<int>(x + k);
                    const float px = (then[0][i + shift] + now[0][i]) * 0.5f + 0.5f + Border + 1, py = (then[1][i + shift] + now[1][i]) * 0.5f + 0.5f + Border + 1;
                    if (px >= 0.0f && py >= 0.0f && px < static_cast<float>(wide) && py < static_cast<float>(rows + 1))
                        m_fallen[static_cast<std::size_t>(static_cast<int>(py)) * wide + static_cast<int>(px)] = kOpen;
                }
            }
        }
        for (int i = 0; i < 5; ++i)
            std::swap(now[i], up[i]);
    }
    // A square of the new picture holds what fell into it or into its neighbours to the left and above. Nothing: it is open.
    const __m128 open = _mm_set1_ps(kOpen);
    for (unsigned int y = 0; y < rows; ++y)
    {
        const float* const above = &m_fallen[static_cast<std::size_t>(y) * wide];
        const float* const here = above + wide;
        float* const out = &m_spread[static_cast<std::size_t>(y) * m_stride];
        for (unsigned int x = 0; x < m_stride; x += 4)              // the last step may write into the next row, which comes later
        {
            const __m128 most = _mm_max_ps(_mm_max_ps(_mm_loadu_ps(above + x), _mm_loadu_ps(above + x + 1)), _mm_max_ps(_mm_loadu_ps(here + x), _mm_loadu_ps(here + x + 1)));
            const __m128 none = _mm_cmplt_ps(most, zero);
            _mm_storeu_ps(out + x, _mm_or_ps(_mm_andnot_ps(none, most), _mm_and_ps(none, open)));
        }
    }
    // Then every square takes the farthest distance of the nine round it, and the border stays open.
    std::fill(m_nearer.begin(), m_nearer.end(), kOpen);
    for (unsigned int y = Border; y + Border < rows; ++y)
    {
        const float* const here = &m_spread[static_cast<std::size_t>(y) * m_stride];
        float* const out = &m_nearer[static_cast<std::size_t>(y) * m_stride];
        const auto column = [here, this](unsigned int x) { return _mm_max_ps(_mm_max_ps(_mm_loadu_ps(here - m_stride + x), _mm_loadu_ps(here + x)), _mm_loadu_ps(here + m_stride + x)); };
        for (unsigned int x = Border; x + Border < m_stride; x += 4)
            _mm_storeu_ps(out + x, _mm_max_ps(_mm_max_ps(column(x - 1), column(x)), column(x + 1)));
        for (unsigned int x = 0; x < Border; ++x)
            out[m_stride - 1 - x] = kOpen;
    }
    m_valid = true;
    return true;
}
#else
bool Cover::see(const std::shared_ptr<const bf2gfx11::DepthPicture>&, const std::vector<Sphere>&, const float[16]) { return false; }     // not written for this processor: nothing is left out
#endif

bool Cover::covers(const float (*corners)[3], unsigned int count) const
{
    if (!m_valid)
        return false;
    Area area;
    int x0, x1, y0, y1;
    if (!areaOf(corners, count, m_view, area) || !range(area.left, area.right, m_across, x0, x1) || !range(area.top, area.bottom, m_down, y0, y1))
        return false;
    const float nearest = area.nearest * 0.99f - 0.1f;             // what covers must stand clearly in front
    for (int y = y0; y <= y1; ++y)
    {
        const float* const row = &m_nearer[static_cast<std::size_t>(y + Border) * m_stride + Border];
        for (int x = x0; x <= x1; ++x)
            if (!(row[x] < nearest))
                return false;
    }
    return true;
}

} // namespace hidden
} // namespace geom
} // namespace hfe
} // namespace dice

#endif
