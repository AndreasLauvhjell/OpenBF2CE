// [TEMP] [CHOSEN, not recovered] Independent instruction oracles; no engine services.
#include "../BF2/Game/ObjectPhaseArithmetic.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#if DEDICATED && !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#include <sys/wait.h>
#include <unistd.h>
#include <xmmintrin.h>
namespace {
namespace arithmetic = dice::hfe::tick_arithmetic;
unsigned checks, failures;
void check(bool value, const char* name)
{ ++checks; if (!value && failures++ < 8) std::fprintf(stderr, "FAIL %s\n", name); }
float scalar(std::uint32_t word) { float value; std::memcpy(&value, &word, 4); return value; }
bool same(float a, float b)
{
    if (std::isnan(a) && std::isnan(b)) return true;
    std::uint32_t x, y; std::memcpy(&x, &a, 4); std::memcpy(&y, &b, 4); return x == y;
}
long double phase(float old, float dt, float impulse, float speed)
{
    // ELF 081DC1E5..081DC203: neither product spills before the sum/compare.
    long double value;
    __asm__ volatile("flds %1; fmuls %2; fmuls %3; fadds %4; fstpt %0"
        : "=m"(value) : "m"(dt), "m"(impulse), "m"(speed), "m"(old) : "st");
    return value;
}
float delay(float minimum, float maximum)
{
    // ELF 0818F9B3..0818F9C9: maximum - minimum, times stored +0, plus minimum.
    const float zero = 0;
    float value;
    __asm__ volatile("flds %1; flds %2; fsub %%st(1), %%st; fmuls %3; faddp; fstps %0"
        : "=m"(value) : "m"(minimum), "m"(maximum), "m"(zero) : "st","st(1)");
    return value;
}
void cameraCases()
{
    const long double tinyStep = phase(1, 0.000000007450580596923828125f, 1, 1);
    const auto value = arithmetic::cameraPhase(1, 0.000000007450580596923828125f, 1, 1);
    check(tinyStep > 1 && bf2x87::quietGreater(value, bf2x87::wide(1)), "081DC1FF live phase crosses one before float store");
    check(bf2x87::store(value) == 1, "081DC203 phase copy still rounds to one");
    for (std::uint32_t i = 0; i != 20000; ++i)
    {
        const float old = scalar(i * 1664525u + 1013904223u);
        const float dt = scalar(i * 22695477u + 1u);
        const float impulse = scalar(i * 1103515245u + 12345u);
        const long double expected = phase(old, dt, impulse, 1);
        const auto actual = arithmetic::cameraPhase(old, dt, impulse, 1);
        check(same(bf2x87::store(actual), static_cast<float>(expected)), "081DC203 phase store");
        check(bf2x87::quietGreater(actual, bf2x87::wide(1)) == (expected > 1), "081DC1FF ordered live compare");
    }
}
void delayCases()
{
    const float maximum = std::numeric_limits<float>::max();
    check(arithmetic::spawnDelay(-maximum, maximum) == -maximum, "0818F9BF subtraction exceeds float without overflowing x87");
    for (std::uint32_t i = 0; i != 20000; ++i)
    {
        const float minimum = scalar(i * 1664525u + 1013904223u);
        const float maximumValue = scalar(i * 22695477u + 1u);
        check(same(arithmetic::spawnDelay(minimum, maximumValue), delay(minimum, maximumValue)), "0818F9C9 delay store");
    }
}
}
int main()
{
    void (*blocks[])() = {cameraCases, delayCases};
    unsigned failed = 0;
    for (unsigned i = 0; i != 2; ++i)
    {
        std::fflush(nullptr);
        const pid_t child = fork();
        if (child == 0)
        {
            // The compared dedicated path uses the normal masked RN/extended
            // control word. Alternate control words are outside these cases.
            const unsigned short control = 0x037f;
            __asm__ volatile("fldcw %0" : : "m"(control));
            _mm_setcsr(0x1f80);
            checks = failures = 0; blocks[i]();
            std::printf("object phase arithmetic block %u: %u checks, %u failures\n", i, checks, failures);
            std::fflush(nullptr); _exit(failures ? 1 : 0);
        }
        int status = 0;
        if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status)) ++failed;
    }
    std::printf("object phase arithmetic: 2 independent blocks, %u failures\n", failed);
    return failed ? 1 : 0;
}
#else
int main() { std::fputs("object phase arithmetic requires a native x86 instruction oracle\n", stderr); return 77; }
#endif
