#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Replay the Windows dedicated endpoint arm.

Expectations come from PE 0x4808CD..0x4809A3: snapshot the inputs, compute
z/y/x before their stores, and add y's z/y products before its x product.
This checks the extracted production arm without engine startup or rendering.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    text = (root / 'Code/BF2/Game/Objects/Game/ModuleWorldObjTemplGame.cpp').read_text()
    begin = text.index('#elif defined(_WIN32)', text.index('Vec3 endpoints[2]'))
    body = text[begin + len('#elif defined(_WIN32)'):text.index('#else', begin)]
    prelude = r'''
#include <cassert>
#include <cmath>
#include "Platform/X87Compat.h"
struct Vec3 { float x, y, z; };
struct Matrix { float m[16]; };
static void transformEndpoints(const Matrix& transform, Vec3 (&endpoints)[2]) {
'''
    checks = r'''
}
int main() {
    Matrix matrix = {{7,11,13,0,17,19,23,0,29,31,37,0,41,43,47,0}};
    Vec3 endpoints[2] = {{2,3,4},{-1,2,-3}};
    transformEndpoints(matrix, endpoints);
    assert(endpoints[0].x == 222 && endpoints[0].y == 246 && endpoints[0].z == 290);
    assert(endpoints[1].x == -19 && endpoints[1].y == -23 && endpoints[1].z == -31);
    Matrix cancellation = {};
    cancellation.m[1] = 1;
    cancellation.m[5] = -std::ldexp(1.0f, 80);
    cancellation.m[9] = std::ldexp(1.0f, 80);
    Vec3 values[2] = {{1,1,1},{2,1,1}};
    transformEndpoints(cancellation, values);
    assert(values[0].y == 1 && values[1].y == 2);
}
'''
    with tempfile.TemporaryDirectory(prefix='collision-transform-', dir=args.build) as temp:
        path = Path(temp)
        cpp, exe = path / 'check.cpp', path / 'check'
        cpp.write_text(prelude + body + checks)
        subprocess.run(['clang++', '-std=c++14', '-DDEDICATED=1', '-include',
                        str(root / 'Code/BF2/Core/BuildConfig.h'),
                        '-I' + str(root / 'Code/BF2'), str(cpp), '-o', str(exe)], check=True)
        subprocess.run([str(exe.resolve())], check=True)
    print('PASS: dedicated endpoint snapshots and PE y association')


if __name__ == '__main__':
    main()
