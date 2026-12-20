#!/usr/bin/env python3
"""[CHOSEN, not recovered] Audit a frozen population of differing client twins.

Only complete equal byte/mask signatures can propose an address-only correction.
Other failures retain their exact reason: instruction alignment or a missing
extent cannot establish client-only code, inlining, or different source logic.
The fixed-seed instruction hold-out gates explicit ledger normalization. This
tool supplies no source identities and does not reconstruct engine behavior.
"""
import argparse
import collections
import csv
import hashlib
import io
import json
from pathlib import Path
import random

import client_classify as effects
import client_ledger as ledger
import console_bindings as console
from input_paths import input_path
import server_twins

ROOT = Path(__file__).resolve().parents[2]
SCOPE = 'tools/tracks/fixtures/diff-scope.csv'
HOLDOUT = 'tools/tracks/fixtures/diff-address-holdout.csv'
SEED, SAMPLE = 39103, 30
FIELDS = ('address', 'server', 'size', 'comparison', 'reason', 'client_ranges',
          'dedicated_ranges', 'client_sha256', 'dedicated_sha256')
REASONS = {
    '': 'addresses-only',
    'different function extents': 'different-extents; semantic-kind-unresolved',
    'client size/ranges mismatch': 'size-disagreement; semantic-kind-unresolved',
    'missing function ranges': 'missing-ranges; semantic-kind-unresolved',
    'masked bytes or masks differ': 'different-instructions; semantic-kind-unresolved',
}


def read(path):
    with path.open(newline='') as stream:
        return list(csv.DictReader(stream))


def csv_text(rows, fields):
    stream = io.StringIO(newline='')
    writer = csv.DictWriter(stream, fields, lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def body_digest(pe, ranges):
    """Bind bytes and every actual AddressSet interval, including its holes."""
    result = hashlib.sha256()
    for start, size in sorted(ranges):
        off = pe.off(start)
        if (off is None or size <= 0 or pe.off(start + size - 1) != off + size - 1
                or off + size > len(pe.data)):
            raise ValueError('unreadable body range')
        result.update(f'{start:08x}+{size}\n'.encode())
        result.update(pe.data[off:off + size])
    return result.hexdigest() if ranges else ''


def range_text(ranges):
    return ';'.join(f'0x{a:08X}+{n}' for a, n in sorted(ranges))


def classify(scope, images, ranges, instructions):
    """Do not turn an unequal or incomplete signature into a semantic verdict."""
    result = []
    seen = set()
    for row in scope:
        if row['address'] in seen:
            raise ValueError('duplicate scope address: ' + row['address'])
        seen.add(row['address'])
        reason = server_twins.compare(row, *images, *ranges, *instructions)
        left = ranges[0].get(int(row['address'], 16), [])
        right = ranges[1].get(int(row['server'], 16), [])
        result.append(dict(address=row['address'], server=row['server'], size=row['size'],
            comparison=REASONS.get(reason, 'unverified; semantic-kind-unresolved'), reason=reason,
            client_ranges=range_text(left), dedicated_ranges=range_text(right),
            client_sha256=body_digest(images[0], left),
            dedicated_sha256=body_digest(images[1], right)))
    return result


def population_digest(rows, comparator):
    """A decision expires when any candidate or the masking implementation changes."""
    normalized = sorted(rows, key=lambda r: int(r['address'], 16))
    return hashlib.sha256(csv_text(normalized, FIELDS).encode() + comparator).hexdigest()


def holdout_addresses(rows, sample=SAMPLE):
    candidates = sorted((r['address'] for r in rows if r['comparison'] == 'addresses-only'),
                        key=lambda a: int(a, 16))
    if len(candidates) < sample:
        raise ValueError('insufficient address-only population for hold-out')
    return sorted(random.Random(SEED).sample(candidates, sample), key=lambda a: int(a, 16))


def approve(rows, reviews, fingerprint, sample=SAMPLE):
    """One wrong, missing, duplicate, or stale judgment keeps the entire gate shut."""
    selected = holdout_addresses(rows, sample)
    if sorted(r['address'] for r in reviews) != sorted(selected):
        raise ValueError('hold-out membership mismatch')
    if any(r['population_sha256'] != fingerprint or r['seed'] != str(SEED)
           or r['verdict'] != 'right' or not r['note'].strip() for r in reviews):
        raise ValueError('hold-out contains a wrong, stale, or undocumented judgment')


def normalize(source, rows):
    """Change only an inspected pair's kind, preserving its recorded source review."""
    candidates = {r['address']: r for r in rows if r['comparison'] == 'addresses-only'}
    result, found = [], set()
    for old in source:
        row = dict(old)
        if row['address'] in candidates:
            evidence = candidates[row['address']]
            if any(row[k] != evidence[k] for k in ('server', 'size')) or row['kind'] not in ('diff', 'same'):
                raise ValueError('ledger pair changed: ' + row['address'])
            row['kind'] = 'same'
            found.add(row['address'])
        result.append(row)
    if found != set(candidates):
        raise ValueError('ledger is missing an address-only candidate')
    ledger.validate(result)
    return result


def summary(rows, fingerprint, approved):
    counts = collections.defaultdict(list)
    for row in rows:
        counts[row['comparison']].append(row['address'])
    lines = ['# Differing client twins', '',
        'Generated by `python3 tools/tracks/diff_pairs.py`. The fixed scope contains '
        f'{len(rows)} originally untied `diff` pairs. These are instruction-comparison '
        'results, not a completed semantic classification or source ties.', '',
        'The address-only rule reuses `server_twins.compare`: both complete exported '
        'AddressSets must agree in relative intervals and lengths, with the client range '
        'sum equal to its imported size. Fresh original-image disassembly must cover '
        'every byte. Only PE HIGHLOW relocations and external relative control-transfer '
        'operands are masked. Opcodes, masks, constants, field offsets and internal '
        'branches must agree. No new mask or range relaxation is used.', '',
        'This applies the existing normalization to imported `diff` candidates, which '
        'the fallback previously never examined. It does not prove the identity or '
        'equivalence of referenced callees, globals, virtual tables or jump tables.', '',
        '| Comparison kind | Count | Example client entries |', '| --- | ---: | --- |']
    for kind, members in sorted(counts.items()):
        lines.append(f'| {kind} | {len(members)} | ' + ', '.join(members[:3]) + ' |')
    lines += ['', f'Population/comparator SHA-256: `{fingerprint}`.', '',
        f'Hold-out: seed {SEED}; {SAMPLE} randomly selected address-only pairs; '
        + ('all recorded instruction judgments are current and right.' if approved else
           'not approved; ledger normalization is blocked.'), '',
        'Judgments: [diff-address-holdout.csv](../../../tools/tracks/fixtures/diff-address-holdout.csv). '
        'A wrong, missing or stale row stops normalization for the entire population.', '',
        '## Remaining evidence', '',
        'The unequal pairs still need full source and instruction comparisons. First '
        'establish complete extents, owning classes, signatures and the ELF counterpart. '
        'Then resolve calls and virtual slots on each differing path before assigning '
        'client-only rendering/sound/input/HUD, dedicated-only work, compiler inlining, '
        'or genuinely different logic. A different extent alone proves none of these. '
        'No largest semantic kind or first-twenty source closure is claimed here.', '']
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--apply-normalization', action='store_true')
    args = parser.parse_args()
    if args.check and args.apply_normalization:
        parser.error('--check cannot write the ledger')
    game = input_path(None, 'BF2_RETAIL_GAME_DIR')
    images, ranges, instructions = [], [], []
    for name in (console.CLIENT, console.DED):
        path, directory = game / name, args.root / 'out/name-map/exports' / console.SUBDIRS[name]
        effects.verify_image(path, directory, name)
        pe = server_twins.Image(path)
        pe.relocations.sort()
        images.append(pe)
        ranges.append({a: sorted(rs) for a, rs in effects.body_ranges(directory / 'effects-ranges.tsv').items()})
        instructions.append(server_twins.disassembly(path))
    ranges[0] = server_twins.supplement_client_ranges(images[0], ranges[0])
    ranges[1] = server_twins.supplement_dedicated_ranges(images[1], ranges[1])
    rows = classify(read(args.root / SCOPE), images, ranges, instructions)
    fingerprint = population_digest(rows, (args.root / 'tools/tracks/server_twins.py').read_bytes())
    approved = False
    try:
        approve(rows, read(args.root / HOLDOUT), fingerprint)
        approved = True
    except (ValueError, FileNotFoundError) as error:
        print(str(error))
        if args.apply_normalization:
            raise
    if args.apply_normalization:
        path = args.root / 'docs/tracks/client/ledger.csv'
        ledger.write_ledger(path, normalize(ledger.load_ledger(path), rows))
    failed = False
    for name, content in [('diff-kinds.csv', csv_text(rows, FIELDS)),
                          ('diff-kinds-summary.md', summary(rows, fingerprint, approved))]:
        path = args.root / 'docs/tracks/client' / name
        if args.check:
            if not path.exists() or path.read_text() != content:
                print('stale: ' + str(path))
                failed = True
        else:
            path.write_text(content)
    print(summary(rows, fingerprint, approved))
    return int(failed)


if __name__ == '__main__':
    raise SystemExit(main())
