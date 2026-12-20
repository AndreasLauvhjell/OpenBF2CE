#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Execute probe file-format and comparison checks."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import json
from compare_candidate import analyze, fnv
from specified_subset import subset


def main():
    probe, build = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    checks = 0

    def run(*args, success=True):
        nonlocal checks
        p = subprocess.run([str(probe), *map(str, args)], capture_output=True, text=True)
        if (p.returncode == 0) != success:
            raise AssertionError((args, p.returncode, p.stdout, p.stderr))
        checks += 1
        return p.stdout

    with tempfile.TemporaryDirectory(prefix='x87-files-', dir=build) as tmp:
        root = Path(tmp)
        for op in ('fsin', 'fcos', 'fptan', 'fpatan', 'fyl2x', 'f2xm1', 'fsqrt',
                   'fyl2xp1', 'acosf', 'asinf', 'atanf', 'atan2f', 'logf', 'log10f', 'powf',
                   'sin', 'cos', 'tan', 'acos', 'log', 'expf'):
            inp, again, a, b = [root/n for n in ('input', 'again', 'a', 'b')]
            run('generate', op, inp, 16)
            run('generate', op, again, 16)
            assert inp.read_bytes() == again.read_bytes(), 'nondeterministic corpus'
            run('run', op, inp, a)
            run('run', op, inp, b)
            text = run('compare', a, b)
            assert 'binary32_diff=0' in text and 'more_ulp=0' in text and 'special_diff=0' in text

        # Check the distance definition independently across a binade, sign and
        # subnormal boundary. Signed zeros and NaNs have their own categories.
        enc = lambda s, e: struct.pack('<QH', s, e)
        av = [enc(0xffffffffffffffff, 0x3fff), enc(0x7fffffffffffffff, 0),
              enc(0, 0), enc(0xc000000000000001, 0x7fff), enc(0x8000000000000000, 0x3fff)]
        bv = [enc(0x8000000000000000, 0x4000), enc(0x8000000000000000, 1),
              enc(0, 0x8000), enc(0xc000000000000002, 0x7fff), enc(0x8000000000000000, 0xbfff)]
        for path, values in ((a, av), (b, bv)):
            path.write_bytes(b''.join(values))
            Path(str(path)+'.status').write_bytes(bytes(2*len(values)))
            Path(str(path)+'.meta').write_text('x87-reference-v1 op=fsin records=5 input_fnv1a64=0 cw=037f\n')
        text = run('compare', a, b)
        assert 'one_ulp=2 more_ulp=1 special_diff=1 zero_sign_diff=1' in text
        b.write_bytes(b.read_bytes()[:-1])
        run('compare', a, b, success=False)  # partial record
        b.write_bytes(b''.join(bv[:-1]))
        run('compare', a, b, success=False)  # whole missing record
        b.write_bytes(b''.join(bv))
        Path(str(b)+'.status').write_bytes(bytes(8))
        run('compare', a, b, success=False)
        Path(str(b)+'.meta').write_text('different corpus\n')
        run('compare', a, b, success=False)
        inp.write_bytes(bytes(19))
        run('run', 'fsin', inp, a, success=False)
        assert not Path(str(a)+'.meta').exists(), 'stale success metadata after failure'
        run('run', 'fsin', inp, inp, success=False)
        assert len(inp.read_bytes()) == 19, 'input overwritten'
        run('generate', 'unknown', inp, success=False)

        # Cross-check the independent three-way reporter against the C++
        # comparator, including special values, signs, binades and subnormals.
        av.append(enc(0x8000000000000000, 0x4000))
        bv.append(av[-1])
        cv = [av[0], bv[1], av[3], av[3], enc(0, 0), av[-1]]
        inp.write_bytes(bytes(20*len(av)))
        meta = (f'x87-reference-v1 op=fsin records={len(av)} '
                f'input_fnv1a64={fnv(inp.read_bytes()):x} cw=037f\n')
        c = root/'c'
        for path, values in ((a, av), (b, bv), (c, cv)):
            path.write_bytes(b''.join(values))
            Path(str(path)+'.status').write_bytes(bytes(2*len(values)))
            Path(str(path)+'.meta').write_text(meta)
        result = analyze(inp, [c, a, b])
        assert result['matches'] == dict(both=1, a_only=2, b_only=1, neither=2)
        assert len(result['binary32_disagreements']) == 2
        for path, key in ((a, 'a'), (b, 'b')):
            text = run('compare', c, path)
            for field, original in (('identical', 'identical'), ('one', 'one_ulp'),
                    ('more', 'more_ulp'), ('special', 'special_diff'), ('zero_sign', 'zero_sign_diff'),
                    ('binary32', 'binary32_diff'), ('binary64', 'binary64_diff'), ('max_units', 'max_ulp')):
                assert f'{original}={result[key][field]} ' in text
        script = Path(__file__).with_name('compare_candidate.py')
        p = subprocess.run([sys.executable, str(script), str(inp), str(c), str(a), str(b)],
                           capture_output=True, text=True, check=True)
        assert json.loads(p.stdout) == result
        checks += 1
        inp.write_bytes(bytes(20*len(av)-1)+b'\1')
        try:
            analyze(inp, [c, a, b])
        except ValueError:
            checks += 1
        else:
            raise AssertionError('wrong input hash accepted')
        for op in ('f2xm1', 'fyl2xp1'):
            run('generate', op, inp, 16)
            run('run', op, inp, a)
            run('run', op, inp, b)
            prefix = root/'subset'
            report = subset(inp, prefix, [a, b])
            selected = Path(str(prefix)+'.inputs')
            run('generate-specified', op, again, 16)
            assert selected.read_bytes() == again.read_bytes()
            run('run', op, selected, c, 'software')
            result = analyze(selected, [c, Path(str(prefix)+'.a'), Path(str(prefix)+'.b')])
            assert result['count'] == report['selected_count']
            assert report['excluded'], 'expected explicit domain exclusions'
    print(f'PASS: {checks} probe process checks, deterministic corpora and malformed-file rejection')


if __name__ == '__main__':
    main()
