// [TEMP] [CHOSEN, not recovered] Device-free checks of the production math constants and
// Aimer constructor, plus UAV turn-rate arithmetic. Unused engine methods are discarded at
// link time; no live services are supplied. Retire when these cases enter the retail reference suite.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma fenv_access(on)
#else
#pragma STDC FENV_ACCESS ON
#endif
#include "../BF2/RendDX9/RendDX9Math.h"
#if !defined(BF2_TEST_SOFT_EXTENDED)
#include "../BF2/AI/AIDLL/AI/AIBotActionPlan/Aimer.h"
#endif
#include "../BF2/Game/Objects/Game/UAVVehicleMath.h"
#include "../BF2/Platform/X87Transcendental.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

#if !defined(_MSC_VER)
// [TEMP] [CHOSEN, not recovered] Fail visibly if production regresses to host
// arc-sine. A host can agree with every finite table row and still be a dependency.
// This executable never calls any other arc-sine consumer.
namespace {
[[noreturn]] void unexpectedHostAsin()
{
    std::fputs("FAIL UAV turnRatePE called host arc-sine\n",stderr);
    std::abort();
}
}
// Bind by link name so the test need not redeclare the platform math header's
// exception specification (Darwin and glibc declare these differently).
#define BF2_TEST_STRING_IMPL(x) #x
#define BF2_TEST_STRING(x) BF2_TEST_STRING_IMPL(x)
#define BF2_TEST_MATH_NAME(x) BF2_TEST_STRING(__USER_LABEL_PREFIX__) #x
extern "C" float rejectHostAsinf(float) __asm__(BF2_TEST_MATH_NAME(asinf));
extern "C" double rejectHostAsin(double) __asm__(BF2_TEST_MATH_NAME(asin));
extern "C" long double rejectHostAsinl(long double) __asm__(BF2_TEST_MATH_NAME(asinl));
float rejectHostAsinf(float) { unexpectedHostAsin(); }
double rejectHostAsin(double) { unexpectedHostAsin(); }
long double rejectHostAsinl(long double) { unexpectedHostAsin(); }
#undef BF2_TEST_MATH_NAME
#undef BF2_TEST_STRING
#undef BF2_TEST_STRING_IMPL
#endif

#if defined(_MSC_VER)
#include "../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
// [TEMP] [CHOSEN, not recovered] Link-only storage for Aimer's unused integration methods.
// This constructor/constant fixture never reads it or calls timer-dependent methods.
// No production image links this definition; no timer service or successful call is fabricated.
namespace dice { namespace hfe { namespace ai {
void* CommonSingletonServer::m_iBFTimer = nullptr;
} } }
#endif

namespace {
int checks;
bool checkBits(float value, std::uint32_t expected, const char* name)
{
    ++checks;
    std::uint32_t actual;
    std::memcpy(&actual, &value, sizeof(actual));
    if (actual == expected)
        return true;
    std::fprintf(stderr, "%s: got 0x%08x, expected 0x%08x\n", name,
                 static_cast<unsigned int>(actual), static_cast<unsigned int>(expected));
    return false;
}

struct BankCase {
    float argument;
    std::uint32_t pe24, pe53, elf64;
};

// Fixed stores from the inspected PE multiply/multiply and ELF multiply/divide sequences.
// PE: BF2.exe 0x5C5EC8..0x5C5EDC and dedicated 0x564AB8..0x564ACC, _CIasin on st0.
// Both use float 0x42652EE0 then 0xBF06BCA2 (client 0x973E98/0x8EA7BC;
// dedicated 0x82FE98/0x7CE454). Client gameplay uses PC24 after D3D9 device creation;
// dedicated startup 0x756E08 selects PC53. Both store C23D7943/423D7943/C1BD7943
// for +1/-1/0.70710677.
// ELF: 081CD529 stores the clamped binary32 argument. CALL 081CD531
// returns [A] live; FMULS 081CD536 gives [round80(A * 0x42652EE0)];
// FDIVS 081CD54B gives [round80(product / 0xBFF33333)]; FSTPS 081CD551
// rounds once to binary32 and pops. No binary32 store of A intervenes.
// The ELF column uses the fixed library policy's independent integer oracle,
// followed by those two native x87 instructions, PC64/round-to-nearest.
// For bank .25, A=3ffd:815f4e705c3e68f3 yields C0F3D4EF;
// for .5, A=3ffe:860a91c16b9b2c23 yields C17CA1AE;
// for +/-1, A=3fff:c90fdaa22168c235 (signed) yields C23D7943/423D7943.
// These are device-free arithmetic fixtures, not captures from a running retail game.
// The non-MSVC PE rows call production with the tree's fixed Asinf value followed
// by the PE's two multiplies at the selected precision. This validates the native
// policy, without claiming MSVCR71 identity. MSVC checks the three recorded PE
// stores (+1, -1 and 0.70710677) through its production CRT arm.
// The library evaluation is integer arithmetic, independent of PC24/PC53;
// only the following FMULs round at that precision before the final FSTPS.
const BankCase bankCases[] = {
    { 0.0f,        0x80000000u, 0x80000000u, 0x80000000u },
    {-0.0f,        0x00000000u, 0x00000000u, 0x00000000u },
    { 0.1f,        0xC04151C6u, 0xC04151C6u, 0xC04151C6u },
    {-0.1f,        0x404151C6u, 0x404151C6u, 0x404151C6u },
    { 0.25f,       0xC0F3D4F0u, 0xC0F3D4F0u, 0xC0F3D4EFu },
    { 0.5f,        0xC17CA1AFu, 0xC17CA1AFu, 0xC17CA1AEu },
    { 0.9f,        0xC20711D1u, 0xC20711D2u, 0xC20711D1u },
    { 1.0f,        0xC23D7943u, 0xC23D7943u, 0xC23D7943u },
    {-1.0f,        0x423D7943u, 0x423D7943u, 0x423D7943u },
    { 0.70710677f, 0xC1BD7943u, 0xC1BD7943u, 0xC1BD7943u }
};

bool checkTurnRates(bool singlePrecision, bool elf)
{
    bool ok = true;
    for (const BankCase& sample : bankCases) {
#if defined(_MSC_VER)
        if (sample.argument!=1.0f && sample.argument!=-1.0f && sample.argument!=0.70710677f)
            continue;
#endif
        volatile float argument = sample.argument;
        float actual;
        if(elf)actual=dice::hfe::world::uavmath::turnRateELF(argument);
        else actual=dice::hfe::world::uavmath::turnRatePE(argument);
        const std::uint32_t expected = elf ? sample.elf64
            : singlePrecision ? sample.pe24 : sample.pe53;
        char name[96];
        std::snprintf(name, sizeof(name), "UAV %s bank %.9g", elf ? "ELF PC64"
            : singlePrecision ? "PE PC24" : "PE PC53/64", sample.argument);
        ok = checkBits(actual, expected, name) && ok;
    }
    return ok;
}

#if defined(BF2X87_NATIVE_EXTENDED) || (defined(_MSC_VER) && defined(_M_IX86))
// [TEMP] A device-free MSVC x86 client must select the PC24 that D3D9 normally sets;
// the dedicated PE uses PC53. Native extended checks also use PC24 as a client reference.
// Restore the caller's control word after each set, as the other numeric checks do.
struct ScopedPrecision {
    unsigned short saved;
    explicit ScopedPrecision(unsigned short precision)
    {
#if defined(_MSC_VER)
        unsigned short controlWord;
        __asm fnstcw controlWord
        saved = controlWord;
#else
        asm volatile("fnstcw %0" : "=m"(saved));
#endif
        const unsigned short control = static_cast<unsigned short>((saved & ~0x300) | precision);
#if defined(_MSC_VER)
        __asm fldcw control
#else
        asm volatile("fldcw %0" : : "m"(control));
#endif
    }
    ~ScopedPrecision()
    {
#if defined(_MSC_VER)
        const unsigned short controlWord = saved;
        __asm fldcw controlWord
#else
        asm volatile("fldcw %0" : : "m"(saved));
#endif
    }
};
#endif
}

int main()
{
    static_assert(sizeof(float) == sizeof(std::uint32_t) && std::numeric_limits<float>::is_iec559,
                  "Retail constants require IEEE binary32");
    bool ok = checkBits(dice::hfe::rendmath::kDegreesToRadians, 0x3C8EFA35u,
                        "RendDX9 degrees to radians");
    ok = checkBits(dice::hfe::rendmath::kRadiansToDegrees, 0x42652EE0u,
                   "RendDX9 radians to degrees") && ok;
#if !defined(BF2_TEST_SOFT_EXTENDED)
    const dice::hfe::ai::Aimer aimer;
    ok = checkBits(aimer.m_angleStep, 0x3C8EFA35u, "Aimer angle step") && ok;
#endif
    ok = checkBits(dice::hfe::world::uavmath::kRadiansToDegrees, 0x42652EE0u,
                   "UAV radians to degrees") && ok;
    ok = checkBits(dice::hfe::world::uavmath::kTurnRateReciprocal, 0xBF06BCA2u,
                   "UAV PE turn-rate reciprocal") && ok;
    ok = checkBits(dice::hfe::world::uavmath::kTurnRateDivisor, 0xBFF33333u,
                   "UAV ELF turn-rate divisor") && ok;
#if defined(_MSC_VER) && defined(_M_IX86)
    {
        ScopedPrecision precision(DEDICATED ? 0x200 : 0x000);
        ok = checkTurnRates(!DEDICATED, false) && ok;
    }
#elif defined(BF2X87_CLIENT_FLOAT)
    ok = checkTurnRates(true, false) && ok;
#elif defined(BF2X87_NATIVE_EXTENDED)
    {
        ScopedPrecision pc24(0x000);
        ok = checkTurnRates(true, false) && ok;
    }
    {
        ScopedPrecision pc53(0x200);
        ok = checkTurnRates(false, false) && ok;
    }
    {
        ScopedPrecision pc64(0x300);
        ok = checkTurnRates(false, false) && ok;
#if DEDICATED
        ok = checkTurnRates(false, true) && ok;
#endif
    }
#elif defined(BF2X87_SOFT_EXTENDED)
    ok = checkTurnRates(false, false) && ok;
#if DEDICATED
    ok = checkTurnRates(false, true) && ok;
#endif
#else
    ok = checkTurnRates(false, false) && ok;
#endif
    if (ok)
        std::printf("degree constants and UAV turn rates: %d checks passed\n", checks);
    return ok ? 0 : 1;
}
