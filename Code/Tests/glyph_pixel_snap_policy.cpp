// [TEMP] [CHOSEN, not recovered] Content-free checks of whole-pixel menu glyph placement
// (GeomMisc/FontSystem/GlyphPixelSnap.h, issue #45). Synthetic layout cells only; no renderer.
#include "../BF2/GeomMisc/FontSystem/GlyphPixelSnap.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace gs = dice::hfe::geom::glyphsnap;
namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL: %s\n", message); }
}

void run(unsigned n, bool mixed, float scale, int start)
{
    const unsigned before = failures;
    const int widths[] = { 7, 4, 11, 6, 9, 8, 5 };
    std::vector<float> lefts(n);
    std::vector<int> out(n), prefix(n);
    int left = start;
    for (unsigned i = 0; i < n; ++i) {
        lefts[i] = static_cast<float>(left);
        left += mixed ? widths[i % 7] : 7;
    }
    gs::snapLefts(lefts.data(), n, scale, out.data());
    double worst = 0;
    bool bounded = true, spacing = true, monotonic = true, identity = true;
    bool prefixes = true, independent = true;
    for (unsigned i = 0; i < n; ++i) {
        const double exact = static_cast<double>(lefts[i]) * scale;
        const double error = out[i] - exact;
        worst = std::max(worst, std::fabs(error));
        bounded = bounded && error > -0.5 && error <= 0.5;
        if (scale == std::floor(scale))
            identity = identity && out[i] == exact;
        if (i) {
            const double advance = (static_cast<double>(lefts[i]) - lefts[i - 1]) * scale;
            spacing = spacing && std::fabs((out[i] - out[i - 1]) - advance) < 1.0;
            monotonic = monotonic && out[i] >= out[i - 1];
        }
        // Check every prefix, including the half-pixel run's middle, rather than its ends only.
        gs::snapLefts(lefts.data(), i + 1, scale, prefix.data());
        for (unsigned j = 0; j <= i; ++j)
            prefixes = prefixes && prefix[j] == out[j];
        int single = 0;
        gs::snapLefts(&lefts[i], 1, scale, &single);
        independent = independent && single == out[i];
    }
    check(bounded, "every glyph is within half a device pixel of its unsnapped origin");
    check(spacing, "adjacent origins change spacing by strictly less than one device pixel");
    check(monotonic, "origins are monotonic for increasing layout positions");
    check(identity, "whole-number scales keep exact layout origins");
    check(prefixes, "extending a run leaves every prefix unchanged");
    check(independent, "the same origin snaps identically in a run and by itself");
    if (failures != before)
        std::printf("  %u %s glyphs, scale %.9g, start %d: worst origin error %.9g px\n",
                    n, mixed ? "mixed-width" : "equal-width", scale, start, worst);
}
}

int main()
{
    const float scales[] = { 1.25f, 1.5f, 1066.0f / 1024.0f, 1440.0f / 800.0f,
                             2400.0f / 1024.0f, 1.0f, 2.0f, 1.1f, 1.875f, 3.0f };
    const unsigned lengths[] = { 30, 60, 200 };
    const int starts[] = { -13, -1, 0, 11 };
    for (float scale : scales)
        for (unsigned n : lengths)
            for (int start : starts) {
                run(n, false, scale, start);
                run(n, true, scale, start);
            }

    // Every 7-unit step at 1.5 is an exact half pixel. Pin both tie directions, including negatives.
    const float ties[] = { -7, -3, -1, 0, 1, 3, 7 };
    const int expected[] = { -10, -4, -1, 0, 2, 5, 11 };
    int out[7];
    gs::snapLefts(ties, 7, 1.5f, out);
    for (unsigned i = 0; i < 7; ++i)
        check(out[i] == expected[i], "half-pixel ties round toward positive infinity");

    check(gs::quadEdge(7, 1.0f) == 6.5f, "scale 1 quad edge retains the pixel-centre bias");
    check(gs::quadEdge(-3, 1.0f) == -3.5f, "negative scale 1 quad edge");
    const float scale = 1066.0f / 1024.0f;
    check(std::fabs(gs::quadEdge(40, scale) * scale - 39.5f) < 1e-4f,
          "quad edge maps to pixel minus one half");
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
