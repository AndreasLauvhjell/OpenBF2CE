#!/usr/bin/env python3
"""[CHOSEN, not recovered] Sample rejected scalar-deleting shapes from both PEs.

The broad suffix selects an inspection population, never a source/body tie.
Judgments in the fixture require reading the complete original bodies. A changed
population invalidates the saved sample. Original image identities are checked.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import random
import re

import function_kinds as kinds
from input_paths import require_input

SEED = 60491
FIXTURE = 'tools/tracks/fixtures/destructor-rejected.csv'
FIELDS = ('population', 'seed', 'address', 'server', 'client_sha256',
          'dedicated_sha256', 'destruction_only', 'evidence')


def suffix_candidate(image, entry):
    record = image.records[entry]
    texts = [t for _, _, t in record['instructions']]
    return (record['complete'] and texts[-1:] == ['ret 0x4']
            and any(re.fullmatch(r'test byte ptr \[(?:ebp|esp) \+ 0x8\], 0x1', t)
                    for t in texts)
            and any(re.fullmatch(r'mov eax, (esi|edi|ebx)', t) for t in texts)
            and any(isinstance(target := image.target(t), str) and
                    '?bf_free@memory@' in target for t in texts if t.startswith('call ')))


def sample(rows):
    payload = [[r[k] for k in ('address', 'server', 'client_sha256', 'dedicated_sha256')]
               for r in rows]
    population = hashlib.sha256(json.dumps(payload, separators=(',', ':')).encode()).hexdigest()
    return [dict(population=population, seed=str(SEED), **row,
                 destruction_only='', evidence='')
            for row in sorted(random.Random(SEED).sample(rows, min(40, len(rows))),
                              key=lambda r: r['address'])]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=kinds.ROOT)
    parser.add_argument('--game', type=Path)
    parser.add_argument('--scratch', required=True, type=Path)
    parser.add_argument('--prepare', action='store_true')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    require_input(parser, args, '--game', 'BF2_RETAIL_GAME_DIR')
    if not args.scratch.is_dir():
        parser.error('--scratch must already exist')
    scope = kinds.read(args.root / kinds.SCOPE)
    images = [kinds.AuditImage(args.root, args.game, image, folder, scope, key, args.scratch)
              for image, folder, key in kinds.IMAGES]
    rejected = []
    for row in scope:
        entries = (int(row['address'], 16), int(row['server'], 16))
        if (all(suffix_candidate(im, entry) for im, entry in zip(images, entries)) and
                not all(kinds.deleting_member(im, entry) for im, entry in zip(images, entries))):
            rejected.append(dict(address=row['address'], server=row['server'],
                client_sha256=images[0].records[entries[0]]['sha256'],
                dedicated_sha256=images[1].records[entries[1]]['sha256']))
    expected = sample(rejected)
    packet = []
    for row in expected:
        packet.append(row['address'] + ' / ' + row['server'])
        for im, key in zip(images, ('address', 'server')):
            packet.append(im.image)
            packet.extend('%s %s' % (kinds.hx(a), text)
                          for a, _, text in im.records[int(row[key], 16)]['instructions'])
    (args.scratch / 'destructor-rejected-instructions.txt').write_text('\n'.join(packet) + '\n')
    if args.prepare:
        path = args.scratch / 'destructor-rejected.csv'
        path.write_text(kinds.csv_text(expected, FIELDS))
        print('%d rejected shapes; sample %d; %s' % (len(rejected), len(expected), path))
        return 0
    actual = kinds.read(args.root / FIXTURE)
    keys = FIELDS[:6]
    if ([tuple(r[k] for k in keys) for r in actual] !=
            [tuple(r[k] for k in keys) for r in expected] or
            any(r['destruction_only'] not in ('yes', 'no', 'undecided') or not r['evidence'].strip()
                for r in actual)):
        raise ValueError('Rejected-shape sample changed or has missing judgments')
    counts = collections.Counter(r['destruction_only'] for r in actual)
    text = '\n'.join([
        '# Destructor classifier omissions', '',
        'The broad flag-bit-0 / return-this / RET4 / deallocation suffix selects an inspection '
        'population only. Both original x86 PEs must have that suffix and at least one must '
        'fail the destruction-only rule. This sample measures omissions; it grants no source ties.', '',
        'Population: %d rejected pairs. Seed: %d. Sample: %d pairs.' %
        (len(rejected), SEED, len(actual)), '',
        'Destruction-only bodies missed: %d. Written cleanup: %d. Undecided: %d.' %
        (counts['yes'], counts['no'], counts['undecided']), '',
        'The [per-pair judgments](../../../tools/tracks/fixtures/destructor-rejected.csv) '
        'record both body hashes. The [callee inventory](../../../tools/tracks/fixtures/destructor-callees.csv) '
        'records the inspected instructions for each of the 48 client callees and its dedicated '
        'counterpart. Written cleanup, source-only typed teardown and unproved transitive/member ownership are excluded '
        'from automatic destruction-only evidence. Source destructor ties remain independent.', '',
        'Zero stores qualify only as the complete reset triple of a recognized vector tidy. '
        'Even that instruction pattern cannot distinguish an authored imitation from compiler '
        'output; an implicit source destructor still requires independent class/member evidence.', '',
    ])
    path = args.root / 'docs/tracks/client/destructor-audit.md'
    if args.check:
        if path.read_text() != text:
            raise ValueError('Stale destructor audit summary')
    else:
        path.write_text(text)
    print('%d rejected pairs; %d inspected; %s' % (len(rejected), len(actual), dict(counts)))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
