// [TEMP] [CHOSEN, not recovered] Match the fixture's supported image and platform.
#if !DEDICATED
// [TEMP] [CHOSEN, not recovered] Content-free checks of the private fade helper.
// Include its production TU and replace that one object in the strict client link.
#include "../BF2/Game/Objects/Fx/ExplosionEffectFlashBang.cpp"
#include <cfenv>
#include <cstdint>
#include <cstring>
#include <cstdio>

int main()
{
#if (defined(__i386__) || defined(__x86_64__)) && !defined(_MSC_VER)
    // [TEMP] The retail rendering thread runs at PC24 after D3D9 initialization.
    struct Precision {
        unsigned short saved;
        Precision() {
            asm volatile("fnstcw %0" : "=m"(saved));
            const unsigned short control = static_cast<unsigned short>(saved & ~0x300);
            asm volatile("fldcw %0" : : "m"(control));
        }
        ~Precision() { asm volatile("fldcw %0" : : "m"(saved)); }
    } precision;
#endif
    using namespace dice::hfe::world;
    unsigned checks = 0, failures = 0;
    const auto check = [&](bool pass, const char* label) {
        ++checks;
        if (!pass) { ++failures; std::fprintf(stderr, "FAIL %s\n", label); }
    };
    check(healFraction(0, 4) == 1 && healFraction(4, 4) == 0,
          "PE67C190 endpoints");
    check(healFraction(-1, 4) == 1 && healFraction(5, 4) == 0,
          "PE67C19E/67C1B6 clamps below zero and above one");
    // Runtime loads keep the compiler from folding at its own extended precision.
    volatile float elapsed = 1, duration = 3;
    const float third = bf2x87::store(healFraction(elapsed, duration));
    std::uint32_t bits;
    std::memcpy(&bits, &third, sizeof(bits));
    check(bits == 0x3f2aaaaa, "PE67C194/67C198 rounds division before subtraction at PC24");
    const std::uint32_t nanBits = 0x7fc12345;
    float nan;
    std::memcpy(&nan, &nanBits, sizeof(nan));
    std::feclearexcept(FE_ALL_EXCEPT);
    check(bf2x87::isNaN(healFraction(nan, 4)) && std::fetestexcept(FE_INVALID),
          "PE67C19E FCOM retains unordered result and signals invalid");
    FadeState state = {0.5f, 1, 1, 1, 1, 0, 4};
    float alpha = -1;
    check(updateChannel(state, alpha, 1) == FadeChanged && state.curHeal == 1 && alpha == 0.375f,
          "PE67C313/67C318 caller multiplies the returned fraction before storing alpha");
    std::printf("flashbang fade: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
#endif
