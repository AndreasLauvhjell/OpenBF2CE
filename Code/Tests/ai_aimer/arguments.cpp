// [TEMP] [CHOSEN, not recovered] Bot maths-library arguments against independent x87 steps.
#include "../../BF2/AI/AIDLL/AI/AIUtils/LibraryArgumentArithmetic.h"
#include <cmath>
#include <cfenv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#if DEDICATED && !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
namespace {
typedef long double ld;
unsigned checks, failures;
std::uint32_t bits(float f) { std::uint32_t b; std::memcpy(&b, &f, 4); return b; }
void check(bool ok, const char* where) { ++checks; if (!ok) { ++failures; std::fprintf(stderr, "FAIL %s\n", where); } }
ld root(ld x)
{
    ld r; __asm__ volatile("fsqrt" : "=t"(r) : "0"(x));
    return r != r ? (ld)::sqrtf((float)x) : r;
}
}
int main()
{
    using namespace dice::hfe::ai::library_argument_arithmetic;
    // 002E06A7..002E0732: unrounded draw products.
    unsigned angleDiffers = 0;
    std::uint32_t state = 0x9E3779B9u;
    for (int i = 0; i < 4000; ++i) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        const std::uint32_t a = state, b = state * 2654435761u;
        volatile ld unit = (ld)a * (ld)2.3283064e-10f; volatile ld twice = unit + unit;
        volatile ld angle = twice * (ld)3.14159274f;
        check(bits(mineProbeAngle(a)) == bits((float)angle), "002E06A7..002E0725 mine probe angle");
        volatile ld unit2 = (ld)b * (ld)2.3283064e-10f; volatile ld span = (ld)7.5f - 2.0L;
        volatile ld distance = span * unit2; distance = distance + 2.0L;
        check(bits(mineProbeDistance(7.5f, b)) == bits((float)distance), "002E070C..002E0732 mine probe distance");
        const float tree = static_cast<float>(static_cast<double>(static_cast<float>(static_cast<double>(a) * 2.3283064e-10)) * 2.0 * 3.1415927);
        angleDiffers += bits(tree) != bits((float)angle);
    }
    check(angleDiffers > 0, "002E06A7 rounded draw and binary64 pi differ for some angles");
    // 002C4D90..002C4E44: tank direction and clamped dot product.
    volatile float nan = std::numeric_limits<float>::quiet_NaN();
    for (float px : {3.0f, -12.75f, 1000.1f}) for (float py : {.5f, -7.0f, 0.0f})
    for (float nx : {.6f, -.8f, 1.0f}) {
        const float ny = std::sqrt(1.0f - nx * nx);
        volatile ld dx = (ld)px - (ld).25f, dy = (ld)py - (ld)-1.5f;
        float x = (float)dx, y = (float)dy;
        volatile ld sq = dx * dx; volatile ld sy = dy * dy; sq = sq + sy;
        const ld length = root(sq);
        if (length == length && length > (ld)1e-06f) {
            volatile ld inverse = 1.0L / length;
            x = (float)((ld)x * inverse); y = (float)(inverse * (ld)y);
        }
        float ax, ay;
        tankDirection(px, py, .25f, -1.5f, ax, ay);
        check(bits(ax) == bits(x) && bits(ay) == bits(y), "002C4D90..002C4E0D tank direction");
        volatile ld dot = (ld)x * nx; volatile ld dy2 = (ld)y * ny; dot = dot + dy2;
        ld c = dot > 1.0L ? 1.0L : (ld)dot;
        if (!(c > -1.0L)) c = -1.0L;
        check(bits(tankAcosArgument(x, y, nx, ny)) == bits((float)c), "002C4E10..002C4E44 tank acos argument");
    }
    check(tankAcosArgument(nan, 0, 1, 0) == -1.0f, "002C4E2E unordered dot becomes -1");
    volatile float aboveOne=3;
    check(tankAcosArgument(aboveOne, 0, 1, 0) == 1.0f, "002C4E2A dot above one becomes one");
    // 001BD26D..001BD2FD / 001BD35D..001BD3ED: no intermediate float stores.
    unsigned quadrantDiffers = 0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i = 0; i < 4000; ++i) {
            state = state * 1664525u + 1013904223u;
            const float x = static_cast<float>(static_cast<std::int32_t>(state)) / 2147483648.0f;
            state = state * 1664525u + 1013904223u;
            const float y = static_cast<float>(static_cast<std::int32_t>(state)) / 2147483648.0f;
            const dice::hfe::Vec2 direction = {x, y}, quadrant = {.70710677f, -.70710677f};
            volatile ld xx = (ld)x * x, yy = (ld)y * y;
            volatile ld sum = xx + yy;
            check(quadrantLengthSquared(direction) == sum, "001BD27A wide direction length");
            volatile ld first = (ld)x * quadrant.x, second = (ld)y * quadrant.y;
            volatile ld dot = first + second;
            if (dot < -1.0L) dot = -1.0L;
            else if (dot > 1.0L) dot = 1.0L;
            const float expected = (float)dot;
            check(bits(quadrantAcosArgument(direction, quadrant)) == bits(expected),
                  "001BD2FD wide quadrant argument");
            volatile ld pitchProduct = (ld)x * 18.0L;
            volatile ld pitchArgument = 1.0L - pitchProduct;
            check(bits(planePitchLogArgument(x)) == bits((float)pitchArgument), "002CF753 pitch log argument");
            volatile ld climbArgument = (ld)x - (ld)y;
            climbArgument = climbArgument * 9.0L; climbArgument = climbArgument + 1.0L;
            check(bits(planeClimbLogArgument(x, y)) == bits((float)climbArgument), "002CF6D0 climb log argument");
            volatile float oldX = x * quadrant.x, oldY = y * quadrant.y;
            volatile float old = oldX + oldY;
            quadrantDiffers += bits(old) != bits(expected);
        }
        check(std::isnan(quadrantAcosArgument({nan, 0}, {1, 0})), "001BD2D9 unordered clamp");
        volatile float two=2;
        check(quadrantAcosArgument({two, 0}, {1, 0}) == 1, "001BD2E5 upper clamp");
        check(quadrantAcosArgument({-two, 0}, {1, 0}) == -1, "001BD334 lower clamp");
    }
    std::fesetround(FE_TONEAREST);
    check(quadrantDiffers > 0, "001BD2FD binary32 dot differs for some directions");
    std::printf("bot library arguments: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
#else
int main() { return 77; }
#endif
