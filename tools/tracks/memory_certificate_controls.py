#!/usr/bin/env python3
"""[CHOSEN, not recovered] Check provider-certificate refusals on private copies.

The byte patches are controls, never executable fixtures. Original program files
are read only. Every result is reproduced by the live comparison used for import
admission, including its object-consumer contracts.
"""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile

from input_paths import input_path
from memory_library_pair import compare, INPUT_IMAGES
from twin_roots import csv_text

ROOT = Path(__file__).resolve().parents[2]


def controls(game, scratch=None):
    fixture = json.loads((ROOT / 'tools/tracks/fixtures/memory-certificate-mutations.json').read_text())
    original = (game / INPUT_IMAGES[1]).read_bytes()
    if hashlib.sha256(original).hexdigest() != fixture['original_sha256']:
        raise ValueError('mutation controls require the attested original provider')
    rows = []
    with tempfile.TemporaryDirectory(dir=scratch) as temporary:
        folder = Path(temporary)
        for name in (INPUT_IMAGES[0], *INPUT_IMAGES[2:]):
            (folder / name).symlink_to((game / name).resolve())
        for control in fixture['controls']:
            data = bytearray(original)
            for patch in control['patches']:
                offset = patch['offset']
                if data[offset] != int(patch['original'], 16):
                    raise ValueError('mutation control baseline byte changed')
                data[offset] = int(patch['replacement'], 16)
            if hashlib.sha256(data).hexdigest() != control['image_sha256']:
                raise ValueError('mutation control image hash changed')
            (folder / INPUT_IMAGES[1]).write_bytes(data)
            reason = ''
            try:
                context = {}
                compare(folder, proof_context=context)
                certificate = context['certificate']
                result = 'equal' if certificate['result'] == 'equal' else 'refuse'
                reason = '; '.join(row['reason'] for row in certificate['failures'])
            except ValueError as error:
                result, reason = 'refuse', str(error)
            rows.append(dict(control=control['control'], attack=control['attack'],
                expected=control['expected'], result=result, reason=reason,
                image_sha256=control['image_sha256']))
            print(f'{control["control"]}: {result}: {reason}', flush=True)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scratch', type=Path, help='existing directory for temporary copies')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows = controls(input_path(None, 'BF2_RETAIL_GAME_DIR'), args.scratch)
    if any(row['expected'] != row['result'] for row in rows):
        raise ValueError('unexpected provider certificate decision')
    content = csv_text(rows, tuple(rows[0]))
    path = ROOT / 'docs/tracks/client/memory-certificate-controls.csv'
    if args.check:
        if not path.exists() or path.read_text() != content:
            raise ValueError('stale provider mutation controls')
    else:
        path.write_text(content)
    print(f'provider mutation controls: {len(rows)} matched; '
          f'{sum(r["result"] == "refuse" for r in rows)} refused', flush=True)


if __name__ == '__main__':
    main()
