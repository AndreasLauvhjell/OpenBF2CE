#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Compare one candidate with two recorded processors.

Usage: compare_candidate.py INPUTS SOFTWARE PROCESSOR_A PROCESSOR_B
Prints JSON, including every binary32 disagreement and its input. No corpus is
generated or changed. Result metadata, input hash, counts and C2 are checked.
"""
import json
from pathlib import Path
import re
import struct
import sys


def decode(b):
    return struct.unpack('<QH', b)


def special(a):
    return a[1] & 32767 == 32767 or bool(a[1] & 32767 and not a[0] >> 63)


def rank(a):
    s, e = a
    n = (max(1, e & 32767)-1)*(1 << 63)+s
    return -n if e & 32768 else n


def ieee(a, width):
    s, e = a
    frac, bias, eb = (23, 127, 8) if width == 32 else (52, 1023, 11)
    sign = (e >> 15) << (width-1)
    exponent = e & 32767
    maximum = (1 << eb)-1
    if exponent == 32767:
        return sign | maximum << frac | (0 if s == 1 << 63 else
            ((s >> (63-frac)) & ((1 << frac)-1)) | (1 << (frac-1)))
    if not s:
        return sign
    power = max(1, exponent)-16383-63
    shift = max(s.bit_length()-frac-1, 1-bias-frac-power)
    if shift > 0:
        q, r = divmod(s, 1 << shift)
        q += r > 1 << (shift-1) or (r == 1 << (shift-1) and q & 1)
    else:
        q = s << -shift
    power += shift
    if q.bit_length() > frac+1:
        q >>= 1
        power += 1
    if not q:
        return sign
    exponent = power+frac+bias if q.bit_length() == frac+1 else 0
    return sign | (maximum << frac if exponent >= maximum else
                   exponent << frac | (q & ((1 << frac)-1)))


def comparison(a, b):
    out = dict(identical=0, one=0, more=0, special=0, zero_sign=0,
               binary32=0, binary64=0, max_units=0)
    for x, y in zip(a, b):
        if x == y:
            out['identical'] += 1
        elif special(x) or special(y):
            out['special'] += 1
        elif not x[0] and not y[0]:
            out['zero_sign'] += 1
        else:
            d = abs(rank(x)-rank(y))
            out['one' if d == 1 else 'more'] += 1
            out['max_units'] = max(out['max_units'], d)
        for width in (32, 64):
            out[f'binary{width}'] += ieee(x, width) != ieee(y, width)
    return out


def fnv(data):
    h = 0xcbf29ce484222325
    for b in data:
        h = ((h ^ b)*0x100000001b3) & ((1 << 64)-1)
    return h


def read(inputs, paths):
    raw = Path(inputs).read_bytes()
    if len(raw) % 20:
        raise ValueError('partial input record')
    expected = len(raw)//20
    meta = [Path(str(p)+'.meta').read_text() for p in paths]
    if len(set(meta)) != 1:
        raise ValueError('different result metadata')
    m = re.fullmatch(r'x87-reference-v1 op=(\w+) records=(\d+) input_fnv1a64=([0-9a-f]+) cw=037f\n', meta[0])
    if not m or int(m[2]) != expected or int(m[3], 16) != fnv(raw):
        raise ValueError('invalid metadata, input hash or count')
    values, statuses = [], []
    for p in paths:
        b, sw = Path(p).read_bytes(), Path(str(p)+'.status').read_bytes()
        if len(b) != expected*10 or len(sw) != expected*2:
            raise ValueError('result/status count mismatch')
        values.append([decode(b[i:i+10]) for i in range(0, len(b), 10)])
        statuses.append([s[0] for s in struct.iter_unpack('<H', sw)])
    return raw, m[1], values, statuses


def analyze(inputs, paths):
    raw, op, (c, a, b), (cs, sa, sb) = read(inputs, paths)
    counts = dict(both=0, a_only=0, b_only=0, neither=0)
    differing = dict(both=0, a_only=0, b_only=0, neither=0)
    examples = []
    for i, (x, y, z) in enumerate(zip(c, a, b)):
        key = 'both' if x == y == z else 'a_only' if x == y else 'b_only' if x == z else 'neither'
        counts[key] += 1
        if y != z:
            differing[key] += 1
        if ieee(x, 32) != ieee(y, 32) or ieee(x, 32) != ieee(z, 32):
            fmt = lambda v: f'{v[1]:04x}{v[0]:016x}'
            examples.append(dict(index=i, x=fmt(decode(raw[i*20:i*20+10])),
                y=fmt(decode(raw[i*20+10:i*20+20])), candidate=fmt(x), a=fmt(y), b=fmt(z)))
    return dict(operation=op, count=len(c), a=comparison(c, a), b=comparison(c, b),
                processors=comparison(a, b), matches=counts, processors_differ=differing,
                c2_diff_a=sum(bool((x ^ y) & 0x400) for x, y in zip(cs, sa)),
                c2_diff_b=sum(bool((x ^ y) & 0x400) for x, y in zip(cs, sb)),
                binary32_disagreements=examples)


if __name__ == '__main__':
    try:
        if len(sys.argv) != 5:
            raise ValueError(__doc__)
        print(json.dumps(analyze(sys.argv[1], sys.argv[2:]), indent=2))
    except (OSError, ValueError) as e:
        sys.exit(f'ERROR {e}')
