// [TEMP] [CHOSEN, not recovered] Device-free check of getRotationZXY's comparisons (Math/Mat4.cpp)
// for unordered and boundary inputs. BF2.exe 0x6D9B40, PE 0x68A720 and ELF 0x83B6980 send an
// unordered m9 into the x = 90 branch and count an unordered component as a direction.
// Built once for the client arm and once for the dedicated arm.
#include "../BF2/Math/Mat4.h"

#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>

namespace {
int failures = 0;
int checks = 0;

void expectExact(float actual, float expected, const char* name)
{
    ++checks;
    if (!(actual == expected))
    {
        std::fprintf(stderr, "%s: got %.9g, expected %.9g\n", name, actual, expected);
        ++failures;
    }
}

void expectNear(float actual, float expected, const char* name)
{
    ++checks;
    if (!(std::fabs(actual - expected) <= 1.0e-4f))
    {
        std::fprintf(stderr, "%s: got %.9g, expected about %.9g\n", name, actual, expected);
        ++failures;
    }
}

void expectNaN(float actual, const char* name)
{
    ++checks;
    if (!(actual != actual))
    {
        std::fprintf(stderr, "%s: got %.9g, expected an unordered value\n", name, actual);
        ++failures;
    }
}

void expectBits(float actual, std::uint32_t expected, const char* name)
{
    std::uint32_t bits;
    std::memcpy(&bits, &actual, sizeof(bits));
    ++checks;
    if (bits != expected)
    {
        std::fprintf(stderr, "%s: got %08x, expected %08x\n", name, bits, expected);
        ++failures;
    }
}

dice::hfe::Mat4 matrix()
{
    return dice::hfe::Mat4::getZero();
}

struct Angles
{
    float z, x, y;
};

Angles angles(const dice::hfe::Mat4& m)
{
    Angles result = { -1234.0f, -1234.0f, -1234.0f };
    dice::hfe::getRotationZXY(m, result.z, result.x, result.y);
    return result;
}
} // namespace

int main()
{
#if defined(_MSC_VER) && defined(_M_IX86)
    // Device-free entry: reproduce the image's active precision without D3D9 startup.
    const unsigned int savedControl = _controlfp(0, 0);
    _controlfp(DEDICATED ? _PC_53 : _PC_24, _MCW_PC);
#endif
    const float nan = std::numeric_limits<float>::quiet_NaN();

    {   // unordered m9: the x = 90 branch
        dice::hfe::Mat4 m = matrix();
        m.m[9] = nan; m.m[2] = 0.5f; m.m[0] = 0.5f;
        const Angles a = angles(m);
        expectNear(a.z, 45.0f, "m9 NaN: z from m2, m0");
        expectExact(a.x, 90.0f, "m9 NaN: x");
        expectExact(a.y, 0.0f, "m9 NaN: y");
    }
    {   // m9 == 1 and m9 == -1: the 90 and -90 branches
        dice::hfe::Mat4 m = matrix();
        m.m[9] = 1.0f; m.m[2] = 0.5f; m.m[0] = 0.5f;
        Angles a = angles(m);
        expectNear(a.z, 45.0f, "m9 1: z");
        expectExact(a.x, 90.0f, "m9 1: x");
        expectExact(a.y, 0.0f, "m9 1: y");
        m.m[9] = -1.0f;
        a = angles(m);
        expectNear(a.z, -45.0f, "m9 -1: z");
        expectExact(a.x, -90.0f, "m9 -1: x");
        expectExact(a.y, 0.0f, "m9 -1: y");
    }
    {   // m9 just inside the unit range: the general branch
        dice::hfe::Mat4 m = matrix();
        m.m[9] = std::nextafter(1.0f, 0.0f); m.m[5] = 1.0f; m.m[10] = 1.0f;
        const Angles a = angles(m);
        ++checks;
        if (!(a.x > 89.0f && a.x < 90.0f))
        {
            std::fprintf(stderr, "m9 below 1: x %.9g outside (89, 90)\n", a.x);
            ++failures;
        }
        expectExact(a.z, 0.0f, "m9 below 1: z");
        expectExact(a.y, 0.0f, "m9 below 1: y");
    }
    {   // an unordered first component counts as a direction in every branch
        dice::hfe::Mat4 m = matrix();
        m.m[9] = nan; m.m[2] = nan; m.m[0] = 0.0f;
        expectNaN(angles(m).z, "x = 90 branch: m2 NaN");
        m.m[9] = -1.0f;
        expectNaN(angles(m).z, "x = -90 branch: m2 NaN");
        m.m[9] = 0.0f; m.m[2] = 0.0f; m.m[1] = nan; m.m[5] = 0.0f; m.m[8] = nan; m.m[10] = 0.0f;
        const Angles a = angles(m);
        expectNaN(a.z, "general branch: m1 NaN");
        expectExact(a.x, 0.0f, "general branch: x");
        expectNaN(a.y, "general branch: m8 NaN");
    }
    {   // an unordered second component behind a small first one
        dice::hfe::Mat4 m = matrix();
        m.m[9] = 0.0f; m.m[1] = 0.0f; m.m[5] = nan; m.m[8] = 0.0f; m.m[10] = nan;
        const Angles a = angles(m);
        expectNaN(a.z, "general branch: m5 NaN");
        expectNaN(a.y, "general branch: m10 NaN");
    }
    {   // the direction threshold: FLT_EPSILON counts, the float below it does not
        dice::hfe::Mat4 m = matrix();
        m.m[9] = 0.0f; m.m[1] = FLT_EPSILON; m.m[8] = -FLT_EPSILON;
        Angles a = angles(m);
        expectNear(a.z, -90.0f, "m1 FLT_EPSILON: z");
        expectNear(a.y, 90.0f, "m8 -FLT_EPSILON: y");
        m.m[1] = std::nextafter(FLT_EPSILON, 0.0f); m.m[8] = -std::nextafter(FLT_EPSILON, 0.0f);
        a = angles(m);
        expectExact(a.z, 0.0f, "m1 below FLT_EPSILON: z");
        expectExact(a.y, 0.0f, "m8 below FLT_EPSILON: y");
    }
    {
        dice::hfe::Mat4 m = matrix();
        m.m[9] = nan;
        m.m[2] = std::nextafter(FLT_EPSILON, 0.0f);
        m.m[0] = -m.m[2];
        const Angles a = angles(m);
        expectExact(a.z, 0.0f, "unordered m9, both components small: z");
        expectExact(a.x, 90.0f, "unordered m9, both components small: x");
        expectExact(a.y, 0.0f, "unordered m9, both components small: y");
        for (float limit : {1.0f, -1.0f, 2.0f, -2.0f})
        {
            m.m[9] = limit;
            m.m[2] = 0.0f; m.m[0] = nan;
            const Angles b = angles(m);
            expectNaN(b.z, "singular branch: unordered second component");
            expectExact(b.x, limit > 0.0f ? 90.0f : -90.0f, "m9 at/beyond unit: x");
            expectExact(b.y, 0.0f, "m9 at/beyond unit: y");
        }
    }
#if !DEDICATED || defined(_WIN32)
    {   // BF2.exe 6D9BA3/6D9C04/6D9C45/6D9C9A: FPATAN stays wide until FMUL/FSTP.
        // PC24 FPATAN(.7f,.2f), FMULS 42652EE0, FSTPS => 42941BF4;
        // spilling the radian result to float first gives 42941BF5.
        dice::hfe::Mat4 m = matrix();
        m.m[1] = -0.7f; m.m[5] = 0.2f;
        m.m[8] = -0.7f; m.m[10] = 0.2f;
        m.m[9] = 0.3f;
        const Angles a = angles(m);
        expectBits(a.z, 0x42941bf4, "single store: general z");
        expectBits(a.y, 0x42941bf4, "single store: general y");
        // _CIasin uses the PC24 square root before FPATAN; the latter still stays wide.
        // Dedicated PE 0x68A7A5..0x68A7B3: the arcsine result stays unrounded through the degree
        // multiply to one store, as in BF2.exe.
        expectBits(a.x, 0x418ba92c, "single store: asin");
        m.m[2] = 0.7f; m.m[0] = 0.2f;
        m.m[9] = 1.0f;
        expectBits(angles(m).z, 0x42941bf4, "single store: positive singular z");
        m.m[9] = -1.0f;
        expectBits(angles(m).z, 0xc2941bf4, "single store: negative singular z");
    }
#endif

#if defined(_MSC_VER) && defined(_M_IX86)
    _controlfp(savedControl, _MCW_PC);
#endif
    std::printf("rotation ZXY: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
