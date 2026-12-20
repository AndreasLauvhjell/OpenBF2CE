#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Select recorded rows without re-running a processor.

Usage: specified_subset.py INPUTS OUTPUT_PREFIX RESULTS_A RESULTS_B
Writes PREFIX.inputs, PREFIX.a, PREFIX.b, their sidecars and PREFIX.excluded.json.
Original files remain unchanged. Exclusions include original indices and inputs.
"""
import json
from pathlib import Path
import struct
import sys
from compare_candidate import read, fnv


def specified(op, x):
    s, e = x
    exponent = e & 32767
    if exponent and not s >> 63:
        return True  # unsupported encoding has the instruction's invalid result
    if exponent == 32767 and s != 1 << 63:
        return True  # NaN quieting is measured independently of the finite domain
    limit = 16383 if op == 'f2xm1' else 16381
    return (max(1, exponent)-1)*(1 << 63)+s <= limit*(1 << 63)


def subset(inputs, prefix, paths):
    raw, op, values, statuses = read(inputs, paths)
    if op not in ('f2xm1', 'fyl2xp1'):
        raise ValueError('only F2XM1 and FYL2XP1 have tested-domain subsets')
    outputs = [Path(str(prefix)+suffix) for suffix in ('.inputs', '.a', '.b', '.excluded.json')]
    originals = {Path(inputs).resolve()}
    originals.update(Path(str(p)+suffix).resolve() for p in paths for suffix in ('', '.meta', '.status'))
    for p in outputs:
        if p.resolve() in originals or any(Path(str(p)+s).resolve() in originals for s in ('.meta', '.status')):
            raise ValueError('input/output paths must differ')
    kept, excluded = [], []
    for i in range(len(raw)//20):
        x, y = struct.unpack('<QH', raw[i*20:i*20+10]), struct.unpack('<QH', raw[i*20+10:i*20+20])
        if specified(op, x):
            kept.append(i)
        else:
            fmt = lambda v: f'{v[1]:04x}{v[0]:016x}'
            excluded.append(dict(index=i, x=fmt(x), y=fmt(y)))
    selected = b''.join(raw[i*20:i*20+20] for i in kept)
    for p in outputs[1:3]:
        manifest = Path(str(p)+'.meta')
        if manifest.exists():
            manifest.unlink()
    outputs[0].write_bytes(selected)
    meta = (f'x87-reference-v1 op={op} records={len(kept)} '
            f'input_fnv1a64={fnv(selected):x} cw=037f\n')
    for p, v, sw in zip(outputs[1:3], values, statuses):
        p.write_bytes(b''.join(struct.pack('<QH', *v[i]) for i in kept))
        Path(str(p)+'.status').write_bytes(b''.join(struct.pack('<H', sw[i]) for i in kept))
        Path(str(p)+'.meta').write_text(meta)
    reason = 'outside [-1,1], including infinities' if op == 'f2xm1' else 'outside tested [-1/4,1/4] subset'
    report = dict(operation=op, original_count=len(raw)//20, selected_count=len(kept),
                  original_input_fnv1a64=f'{fnv(raw):x}', reason=reason, excluded=excluded)
    outputs[3].write_text(json.dumps(report, indent=2)+'\n')
    return report


if __name__ == '__main__':
    try:
        if len(sys.argv) != 5:
            raise ValueError(__doc__)
        result = subset(sys.argv[1], sys.argv[2], sys.argv[3:])
        print(f"{result['operation']} selected={result['selected_count']} excluded={len(result['excluded'])}")
    except (OSError, ValueError) as e:
        sys.exit(f'ERROR {e}')
