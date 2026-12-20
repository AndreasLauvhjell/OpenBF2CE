#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Describe proposed helpers; change no engine code.

Print one CSV row for every live or stored transcendental result in the existing
inventory. Helper names are proposals for Platform/X87Compat.h, not existing APIs.
The inventory is static instruction evidence, not a measurement of call frequency.
"""
import csv
from pathlib import Path
import sys

HELPERS = {
    'sinf': ('sinFloatReturn', 'FSIN; scalar-library FPREM1 continuation remains open'),
    'sin': ('sinDoubleReturn', 'binary64 argument and scalar-library reduction remain open'),
    'cosf': ('cosFloatReturn', 'FCOS; scalar-library FPREM1 continuation remains open'),
    'cos': ('cosDoubleReturn', 'binary64 argument and scalar-library reduction remain open'),
    'tanf': ('tanFloatReturn', 'FPTAN; scalar-library FPREM1 continuation remains open'),
    'acosf': ('acosFloatReturn', 'Acosf composition'),
    'acos': ('acosDoubleReturn', 'binary64 composition remains open'),
    'asinf': ('asinFloatReturn', 'Asinf composition'),
    'atanf': ('atanFloatReturn', 'Atanf composition'),
    'atan2f': ('atan2FloatReturn', 'Atan2f composition; public arguments y,x'),
    'logf': ('logFloatReturn', 'Logf composition'),
    'log': ('logDoubleReturn', 'binary64 composition remains open'),
    'log10f': ('log10FloatReturn', 'Log10f composition'),
    'powf': ('powFloatReturn', 'Powf composition'),
    'expf': ('expFloatReturn', 'binary32 exp composition remains open'),
}


def main():
    source = Path(__file__).resolve().parents[3]/'docs/tracks/bf2/library-returns.csv'
    with source.open(newline='') as f:
        rows = [r for r in csv.DictReader(f) if r['result_effect_class'] in (
            'live-with-possible-effect', 'live-at-boundary-only', 'float-only', 'double-only')]
    writer = csv.writer(sys.stdout, lineterminator='\n')
    writer.writerow(('image', 'call_address', 'caller', 'library_function', 'argument_format',
                     'result_effect_class', 'proposed_helper', 'materialization', 'scope'))
    counts = {'live': 0, 'stored': 0}
    for r in rows:
        h, scope = HELPERS[r['library_function']]
        live = r['result_effect_class'].startswith('live-')
        if live:
            materialization = 'retain Real through the documented downstream operations and stores'
        else:
            width = 'storeDouble' if r['result_effect_class'] == 'double-only' else 'store'
            materialization = f'bf2x87::{width} at each attested store; preserve intervening exact sign/doubling operations'
        counts['live' if live else 'stored'] += 1
        writer.writerow((r['image'], r['call_address'], r['caller'], r['library_function'],
                         r['argument_format'], r['result_effect_class'], 'bf2x87::'+h,
                         materialization, scope))
    if counts != {'live': 223, 'stored': 172}:
        raise ValueError(f'inventory changed: {counts}')
    print(f'PASS integration inventory: {counts["live"]} live, {counts["stored"]} stored', file=sys.stderr)


if __name__ == '__main__':
    main()
