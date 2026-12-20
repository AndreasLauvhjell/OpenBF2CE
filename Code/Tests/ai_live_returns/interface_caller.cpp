// [TEMP] [CHOSEN, not recovered] AI-side calls through engine-built virtual interfaces.
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTerrain.h"
#include <cmath>
#include <cstdio>
#include <limits>

using namespace dice::hfe;
using namespace dice::hfe::ai;
IBFTimer* engineTimer(double value, bool usePrecise);
IAITerrain* engineTerrain();

static bool equal(double actual, double expected)
{
    return (std::isnan(actual) && std::isnan(expected)) ||
        (actual == expected && (actual != 0 || std::signbit(actual) == std::signbit(expected)));
}

int main()
{
    const double values[] = {1.25, -3.5, 0.0, -0.0, 1.0 + std::ldexp(1.0, -30),
        std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN()};
    unsigned checks = 0, failures = 0;
    for (double value : values) {
        const double time = static_cast<double>(engineTimer(value, false)->getUpdateTime());
        const Vec3 position = {0, static_cast<float>(value), 0};
        IAITerrain* terrain = engineTerrain();
        const double altitude = static_cast<double>(terrain->getAltitude(position));
        const double slope = static_cast<double>(terrain->getSlope(position.y, 0));
        const bool results[] = {equal(time, value), equal(altitude, position.y), equal(slope, position.y)};
        const char* names[] = {"IBFTimer::getUpdateTime", "IAITerrain::getAltitude", "IAITerrain::getSlope"};
        for (unsigned i = 0; i < 3; ++i) {
            ++checks;
            if (!results[i]) { ++failures; std::fprintf(stderr, "FAIL %s for %.17g\n", names[i], value); }
        }
    }
    const long double time = engineTimer(0, true)->getUpdateTime();
    const Vec3 position = {0, 0, 0};
    const long double altitude = engineTerrain()->getAltitude(position);
    checks += 2;
#if !defined(_MSC_VER) && LDBL_MANT_DIG == 64 \
    && !defined(BF2_TEST_SOFT_EXTENDED) && !defined(BF2_TEST_CLIENT_FLOAT)
    const long double expectedTime = 1.0L + std::ldexp(1.0L, -60);
    const long double expectedAltitude = 1.0L + std::ldexp(1.0L, -30);
#else
    const long double expectedTime = 1;
    const long double expectedAltitude = 1;
#endif
    if (time != expectedTime) { ++failures; std::fputs("FAIL timer live precision\n", stderr); }
    if (altitude != expectedAltitude) { ++failures; std::fputs("FAIL altitude live precision\n", stderr); }
    std::printf("AI interface ABI: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
