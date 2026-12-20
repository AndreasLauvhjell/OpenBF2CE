#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Check the production collision-copy statements.

This extracts both platform arms verbatim and compares them with the PE's x87
and ELF's integer-copy instructions. It exercises no projectile callbacks, game startup or content.
Scratch sources and executables live in, and are removed from, the given build.
"""
import argparse
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'Code/BF2/Game/Objects/Projectiles/GenericProjectile.cpp'
PROBE = r'''
#include <cfenv>
#include <cstdint>
#include <cstdio>
#include <cstring>
// Select the production Windows arm after host standard headers have loaded.
#if defined(TEST_WINDOWS_X86)
#define _WIN32 1
#define _M_IX86 600
#endif
struct Vec { float x, y, z; };
struct Copy {
    Vec m_vector1CC;
    void copy(const Vec& vecB) {
BLOCK
    }
};
static void oracle(const Vec* source, Vec* destination) {
#if defined(_WIN32) && defined(_M_IX86)
    __asm__ __volatile__(
        "flds 8(%[src])\n\t"
        "flds 4(%[src])\n\t"
        "movl (%[src]), %%eax\n\t"
        "fstps 4(%[dst])\n\t"
        "movl %%eax, (%[dst])\n\t"
        "fstps 8(%[dst])"
        : : [src] "r" (source), [dst] "r" (destination)
        : "eax", "st", "st(1)", "memory");
#else
    __asm__ __volatile__(
        "movl 8(%[src]), %%eax\n\t"
        "movl 4(%[src]), %%ecx\n\t"
        "movl (%[src]), %%edx\n\t"
        "movl %%edx, (%[dst])\n\t"
        "movl %%ecx, 4(%[dst])\n\t"
        "movl %%eax, 8(%[dst])"
        : : [src] "r" (source), [dst] "r" (destination)
        : "eax", "ecx", "edx", "memory");
#endif
}
int main() {
    const std::uint32_t cases[][3] = {
        {0x3f800000,0x40000000,0x40400000}, {0x80000000,0,0x80000000},
        {0x7f800001,0x3f800000,0x40000000}, {0x3f800000,0x7f800123,0x40000000},
        {0x3f800000,0x40000000,0xff800456}, {0x7f800111,0x7f800222,0xff800333},
        {0x7fc00111,0x7fc00222,0xffc00333}, {0x7f800000,0xff800000,0x3f800000},
        {1,0x80000001,0x007fffff}
    };
    unsigned count = 0;
    for (const auto& bits : cases) {
        for (unsigned overlap = 0; overlap < 2; ++overlap) {
            Copy actual = {}, expected = {};
            Vec actualSource, expectedSource;
            std::memcpy(&actualSource, bits, 12);
            std::memcpy(&expectedSource, bits, 12);
            if (overlap) {
                std::memcpy(&actual.m_vector1CC, bits, 12);
                std::memcpy(&expected.m_vector1CC, bits, 12);
            }
            std::feclearexcept(FE_ALL_EXCEPT);
            oracle(overlap ? &expected.m_vector1CC : &expectedSource, &expected.m_vector1CC);
            const bool expectedInvalid = std::fetestexcept(FE_INVALID) != 0;
            std::feclearexcept(FE_ALL_EXCEPT);
            actual.copy(overlap ? actual.m_vector1CC : actualSource);
            const bool actualInvalid = std::fetestexcept(FE_INVALID) != 0;
            if (std::memcmp(&actual, &expected, sizeof(actual)) || actualInvalid != expectedInvalid) {
                std::fprintf(stderr, "FAIL collision copy case %u overlap %u\n", count / 2, overlap);
                return 1;
            }
            ++count;
        }
    }
    std::printf("projectile collision copy: %u oracle cases passed\n", count);
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    args = parser.parse_args()
    if platform.machine() not in ('x86_64', 'AMD64'):
        parser.error('the instruction oracle requires an x86-64 host')
    if not args.build_dir.is_dir():
        parser.error('reuse an existing build directory')
    if shutil.disk_usage(Path.home()).free < 10 * 1024 ** 3:
        parser.error('less than 10 GiB free; compilation refused')
    text = SOURCE.read_text()
    start = text.rindex('#if defined(_WIN32) && defined(_M_IX86)', 0,
                        text.index('    const auto collisionLoad = [](float value) {'))
    end = text.index('#endif', start) + len('#endif')
    block = text[start:end]
    with tempfile.TemporaryDirectory(prefix='collision-copy-', dir=args.build_dir) as directory:
        cpp, binary = Path(directory) / 'probe.cpp', Path(directory) / 'probe'
        cpp.write_text(PROBE.replace('BLOCK', block))
        for arm, defines in (('ELF/POSIX', []), ('Windows x86', ['-DTEST_WINDOWS_X86=1'])):
            for dedicated in (0, 1):
                print(f'{arm}, DEDICATED={dedicated}:', flush=True)
                subprocess.run(['clang++', '-std=c++14', '-O2', '-ffp-contract=off', '-fno-strict-aliasing',
                                f'-DDEDICATED={dedicated}', *defines,
                                '-include', str(ROOT / 'Code/BF2/Core/BuildConfig.h'),
                                str(cpp), '-o', str(binary)], check=True)
                subprocess.run([str(binary), '+noSound', '1'], check=True)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
