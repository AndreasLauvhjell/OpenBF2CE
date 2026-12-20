// [TEMP] [CHOSEN, not recovered] Independent instruction oracles; no services.
#include "../BF2/Math/EventValueArithmetic.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#if DEDICATED && !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#include <sys/wait.h>
#include <unistd.h>
#include <xmmintrin.h>
namespace {
namespace arithmetic = dice::hfe::event_arithmetic;
unsigned checks, failures;
void check(bool value, const char* name)
{ ++checks; if (!value && failures++ < 8) std::fprintf(stderr, "FAIL %s\n", name); }
float scalar(std::uint32_t bits) { float value; std::memcpy(&value, &bits, 4); return value; }
bool same(float a, float b)
{
    if (std::isnan(a) && std::isnan(b)) return true;
    std::uint32_t x, y; std::memcpy(&x, &a, 4); std::memcpy(&y, &b, 4); return x == y;
}
float acceptance(float ratio)
{
    // 0847E4F1..0847E513, including the two conditional moves' unordered case.
    float value; const float scale = 100;
    __asm__ volatile("fld1; flds %1; fldz; fxch %%st(1); fucomi %%st(2), %%st; "
        "fcmovnbe %%st(2), %%st; fxch %%st(1); fucomi %%st(1), %%st; "
        "fcmovbe %%st(1), %%st; fstp %%st(1); fsubrp; fmuls %2; fstps %0"
        : "=m"(value) : "m"(ratio), "m"(scale) : "st", "cc","st(1)","st(2)");
    return value;
}
bool empty(float capacity, float speed, float current, float shared)
{
    // 081BEC14..081BEC46. The capacity equality is ordered; both storage
    // tests accept unordered. Division remains extended until both compares.
    if (capacity == -1) return false;
    const float five = 5; unsigned char above, below;
    __asm__ volatile("flds %2; fdivs %3; flds %4; fucomip %%st(1), %%st; "
        "seta %0; flds %5; fucomip %%st(1), %%st; setbe %1; fstp %%st(0)"
        : "=qm"(above), "=qm"(below) : "m"(speed), "m"(five), "m"(current), "m"(shared) : "st", "cc","st(1)");
    return !above && below;
}
void packetCases()
{
    for (std::uint32_t i = 0; i != 20000; ++i)
    {
        const float x = scalar(i * 1664525u + 1013904223u);
        check(same(arithmetic::packetAcceptance(x), acceptance(x)), "0847E513 packet acceptance store");
    }
}
void supplyCases()
{
    const float nan = scalar(0x7fc00001);
    check(arithmetic::emptySupply(1, 1, nan, nan), "081BEC38/46 unordered storage accepted");
    check(!arithmetic::emptySupply(-1, nan, nan, nan), "081BEC20 infinite storage sentinel");
    for (std::uint32_t i = 0; i != 20000; ++i)
    {
        const float speed = scalar(i * 1664525u + 1013904223u);
        const float current = speed / 5.0f;
        const float shared = scalar(i * 22695477u + 1u);
        check(arithmetic::emptySupply(1, speed, current, shared) == empty(1, speed, current, shared), "081BEC30..46 live threshold comparisons");
    }
}
void animationCases()
{
    for (std::uint32_t i = 0; i != 20000; ++i)
    {
        const float a = scalar(i * 1664525u + 1013904223u), b = scalar(i * 22695477u + 1u);
        long double expected;
        __asm__ volatile("flds %1; fadds %2; fstpt %0" : "=m"(expected) : "m"(a), "m"(b) : "st");
        const auto actual = arithmetic::animationEnd(a, b);
        check(bf2x87::quietGreater(actual, bf2x87::wide(0)) == (expected > 0), "0833AE36 live animation end selection");
        check(same(bf2x87::store(actual), static_cast<float>(expected)), "0833AE25 selected length store");
    }
}
void mapCases()
{
    for (std::uint32_t i = 0; i != 20000; ++i)
    {
        const float x = scalar(i * 1664525u + 1013904223u); std::int32_t expected;
        __asm__ volatile("cvttss2si %1, %0" : "=r"(expected) : "x"(x));
        check(arithmetic::mapSize(x) == expected, "083D26B9 CVTTSS2SI masked-invalid and truncation");
    }
}
void tickCases()
{
    for (std::uint32_t i = 0; i != 20000; ++i)
    {
        const unsigned count = i * 1664525u + 1013904223u;
        const std::int64_t integerCount = count;
        const double step = static_cast<double>(scalar(i * 22695477u + 1u)); double expected;
        __asm__ volatile("fildq %1; fstpl %0; fldl %2; fmull %0; fstpl %0"
            : "=m"(expected) : "m"(integerCount), "m"(step) : "st");
        const double actual = arithmetic::tickTime(count, step);
        std::uint64_t x, y; std::memcpy(&x, &actual, 8); std::memcpy(&y, &expected, 8);
        check(x == y || (std::isnan(actual) && std::isnan(expected)), "083D27B8 world clock double store");
    }
}
}
int main()
{
    void (*blocks[])() = {packetCases, supplyCases, animationCases, mapCases, tickCases};
    unsigned failed = 0;
    for (unsigned i = 0; i != 5; ++i)
    {
        std::fflush(nullptr); const pid_t child = fork();
        if (child == 0)
        {
            const unsigned short control = 0x037f;
            __asm__ volatile("fldcw %0" : : "m"(control)); _mm_setcsr(0x1f80);
            checks = failures = 0; blocks[i]();
            std::printf("event value arithmetic block %u: %u checks, %u failures\n", i, checks, failures);
            std::fflush(nullptr); _exit(failures ? 1 : 0);
        }
        int status = 0;
        if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status)) ++failed;
    }
    std::printf("event value arithmetic: 5 independent blocks, %u failures\n", failed);
    return failed ? 1 : 0;
}
#else
int main() { std::fputs("event value arithmetic requires a native x86 oracle\n", stderr); return 77; }
#endif
