#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Numeric replay of the shared engine receive channels.

Extract the production decoder and channel expressions, with only the stream and
object queries replaced. Golden value: BF2.exe 0x638FFE..0x639089, dedicated PE
0x5EB0AE..0x5EB139; attack-angle receiver 0x6391AF/0x5EB25F.
No game entry, devices, content or sockets are used.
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
    source = (root / 'Code/BF2/Game/Objects/Networkables/EngineNetworkable.cpp').read_text()
    begin = source.index('float dequantiseUnit16(')
    end = source.index('} // namespace', begin)
    helpers = source[begin:end]
    begin = source.index('#if DEDICATED && !defined(_MSC_VER)\n    using namespace bf2x87;',
                         source.index('void EngineNetworkable::setNetUpdate'))
    end = source.index('    if (mask & 0x200)', begin)
    channels = source[begin:end].replace('namespace a=engine_network_arithmetic;',
                                         'namespace a=dice::hfe::engine_network_arithmetic;')
    simple = (root / 'Code/BF2/Game/Objects/Networkables/SimpleObjectNetworkable.cpp').read_text()
    begin = simple.index('unsigned int bitsToHold(')
    end = simple.index('\nvoid rangedOutOfBounds', begin)
    width = simple[begin:end]
    prelude = '#include "' + str(root / 'Code/BF2/Physics/EngineNetworkArithmetic.h') + '"\n' + r'''
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>
namespace io {
struct BitStream {
    std::vector<std::pair<unsigned, unsigned>> values;
    unsigned at = 0;
    void readBits(unsigned* out, unsigned bits) {
        assert(at < values.size() && values[at].second == bits);
        *out = values[at++].first;
    }
};
}
struct Vec3 { float x=0, y=0, z=0; };
namespace world {
struct EngineTemplate {
    Vec3 m_minRotation, m_maxRotation, m_maxSpeed;
    int type=0;
    mutable int typeQueries=0, angleQueries=0;
    int getEngineType() const { ++typeQueries; return type; }
    float getMaxAngleOfAttack() const { ++angleQueries; return -8.0f; }
};
}
struct Engine { int type=0, queries=0; };
static int engineState(Engine* e) { ++e->queries; return e->type; }
static world::EngineTemplate* engineTemplateOf(world::EngineTemplate* t) { return t; }
struct Record {
    float forwardSpeed=0, lateralSpeed=0, angularRate=0;
    float field1C4=0, field1D4=0, throttle=0, field1D8=0;
};
'''
    checks = r'''
int main(int argc, char** argv) {
    if (argc>1) {
        volatile unsigned bound=static_cast<unsigned>(std::strtoul(argv[1],nullptr,10));
        volatile unsigned value=bitsToHold(bound); (void)value; return 1;
    }
    assert(bitsToHold(0)==1 && bitsToHold(1)==1 && bitsToHold(2)==2);
    assert(bitsToHold(0x7FFFFFFFu)==31);
    world::EngineTemplate t;
    t.m_minRotation.z=-40; t.m_maxRotation.z=30; t.m_maxSpeed.z=2;
    t.m_minRotation.x=-3; t.m_maxRotation.x=4;
    Engine engine;
    Record rec;
    io::BitStream angular{{{42597,16}}}; // 0.75 sent with |maxSpeed.z|=2.
    receive(angular,0x10,&t,&engine,rec);
    assert(angular.at==1 && std::fabs(rec.angularRate-14.998854f)<0.000002f);
    assert(rec.forwardSpeed==0 && rec.lateralSpeed==0);
    io::BitStream forward{{{65535,16},{65535,16}}};
    receive(forward,0x14,&t,&engine,rec);
    assert(rec.forwardSpeed==50 && rec.angularRate==50);
    engine.type=0x20; t.type=0;
    io::BitStream attack{{{65535,16}}};
    receive(attack,0x100,&t,&engine,rec);
    assert(attack.at==1 && rec.field1D8==10 && t.angleQueries==1 && t.typeQueries==0);
    engine.type=0; t.type=0x20;
    io::BitStream skipped;
    receive(skipped,0x100,&t,&engine,rec);
    assert(skipped.at==0 && t.angleQueries==1 && t.typeQueries==0);
    assert(engine.queries==4);
    for (unsigned q : {32767u,32768u}) {
        io::BitStream dead{{{q,16}}}; assert(dequantiseUnit16(dead)==0);
    }
    std::puts("PASS: client engine angular decode 14.998854, forward range, object attack gate, deadzone and range widths");
}
'''
    with tempfile.TemporaryDirectory(prefix='engine-decode-', dir=args.build) as temp:
        cpp, exe = Path(temp) / 'check.cpp', Path(temp) / 'check'
        cpp.write_text(prelude + helpers + width + '\nvoid receive(io::BitStream& stream, unsigned mask, '
                       'world::EngineTemplate* m_object, Engine* m_engine, Record& rec) {\n'
                       'const world::EngineTemplate* templ=m_object;\n' + channels + '}\n' + checks)
        for dedicated in (0, 1):
            subprocess.run(['clang++', '-std=c++14', '-O2', '-fsanitize=undefined',
                            '-fno-sanitize-recover=all', '-DDEDICATED=' + str(dedicated),
                            '-include', str(root / 'Code/BF2/Core/BuildConfig.h'),
                            str(cpp), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
            # The PE's SHL uses CL modulo 32. Width 32 gives mask zero, not
            # UINT_MAX; an upper count above 2^31-1 loops rather than completing.
            try:
                result = subprocess.run([str(exe), '2147483648'], timeout=0.25, capture_output=True)
            except subprocess.TimeoutExpired:
                pass
            else:
                raise AssertionError(('large bound unexpectedly finished', result.returncode, result.stderr))
    print('PASS: oversized local range retains the PE loop without an undefined shift')


if __name__ == '__main__':
    main()
