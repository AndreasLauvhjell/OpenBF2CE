#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Replay saved corpora and sample fresh inputs.

No engine processes, network access or game content. Logs/results stay under the
existing build directory. At most two checks run concurrently; no builds run here.
"""
import argparse
import concurrent.futures
import json
from pathlib import Path
import subprocess
import sys

sys.dont_write_bytecode = True
from compare_candidate import analyze

OPS = ('fsin', 'fcos', 'fptan', 'fpatan', 'fyl2x', 'f2xm1', 'fsqrt', 'fyl2xp1',
       'acosf', 'asinf', 'atanf', 'atan2f', 'logf', 'log10f', 'powf')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('build', type=Path)
    p.add_argument('--random', type=int, default=10_000_000)
    p.add_argument('--sample', type=int, default=200_000)
    p.add_argument('--jobs', type=int, choices=(1, 2), default=2)
    p.add_argument('--phase', choices=('corpus', 'random', 'portable', 'cost', 'sample'), default='corpus')
    p.add_argument('--executable', type=Path, help='override the check executable, e.g. for another architecture')
    p.add_argument('--no-tables', action='store_true', help='skip reprinting the saved processor comparison tables')
    p.add_argument('--operations', nargs='+', choices=OPS, default=OPS)
    a = p.parse_args()
    build = a.build.resolve()
    exe = build / 'Code/Tests/x87_reference/x87_fast_check'
    if a.phase == 'portable':
        exe = exe.with_name('x87_fast_portable_check')
    if a.executable:
        exe = a.executable.resolve()

    def run(op):
        if a.phase == 'random':
            seed = hex(0xd1b54a32d192ed03 ^ (OPS.index(op)*0x9e3779b97f4a7c15 & ((1 << 64)-1)))
            command = [str(exe), 'random', op, str(a.random), str(a.sample), seed, str(build/(op+'.fresh'))]
        elif a.phase == 'sample':
            command = [str(exe), 'corpus', op, str(build/(op+'.fresh.inputs')), str(build/(op+'.fresh.oracle'))]
        else:
            base = op + ('.specified' if op in ('f2xm1', 'fyl2xp1') else '')
            command = [str(exe), 'cost', op, str(build/(base+'.inputs'))] if a.phase == 'cost' else [
                str(exe), 'corpus', op, str(build/(base+'.inputs')),
                str(build/(base+'.software')), str(build/(base+'.'+a.phase+'.fast'))]
        log = build / (op+'.fast-'+a.phase+'.log')
        with log.open('w') as f:
            result = subprocess.run(command, stdout=f, stderr=subprocess.STDOUT)
        if result.returncode:
            raise RuntimeError(f'{op}: {log.read_text()}')
        lines = log.read_text().splitlines()
        print('\n'.join(lines[-2:]), flush=True)
        if a.phase in ('corpus', 'portable') and not a.no_tables:
            recordings = [build/(base+'.a'), build/(base+'.b')] if base.endswith('.specified') else [build/(base+'.intel'), build/(base+'.amd')]
            measured = analyze(build/(base+'.inputs'), [build/(base+'.'+a.phase+'.fast'), *recordings])
            expected = analyze(build/(base+'.inputs'), [build/(base+'.software'), *recordings])
            if measured != expected:
                raise RuntimeError(f'{op}: processor comparison table changed')
            (build/(op+'.fast-'+a.phase+'.json')).write_text(json.dumps(measured, indent=2)+'\n')
        return op

    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
        list(pool.map(run, a.operations))
    print(f'PASS {a.phase}: {len(a.operations)} operations', flush=True)


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError, ValueError) as e:
        sys.exit(f'FAIL {e}')
