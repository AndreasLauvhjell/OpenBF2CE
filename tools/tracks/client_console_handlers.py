#!/usr/bin/env python3
"""Validate retained BF2.exe console-handler inspections against original bytes and source.

[CHOSEN, not recovered] Analysis tooling. This checks inspection provenance, not
semantic equality. The CSV's comparisons are manual instruction/source findings.
No original image is executed; local objdump listings stay outside tracked source.
"""
import argparse
import bisect
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

from input_paths import require_input
from pe_evidence import PE

ROOT = Path(__file__).resolve().parents[2]


def digest(body):
    return hashlib.sha256(json.dumps(body, separators=(',', ':')).encode()).hexdigest()


def instructions(path, entries):
    """Retain complete local windows; a flow escaping a window fails validation."""
    entries = sorted(entries)
    result = {}
    with path.open() as stream:
        for line in stream:
            match = re.match(r'\s*([0-9a-f]+):\s+([a-z][a-z0-9]*)\s*(.*)', line)
            if not match:
                continue
            address = int(match[1], 16)
            index = bisect.bisect_right(entries, address) - 1
            if index >= 0 and address < entries[index] + 0x2000:
                result[address] = (match[2], match[3].split(' <')[0])
    return result


def body(insns, entry, next_address=None):
    """Read every reachable instruction, including blocks after an early return."""
    if next_address is None:
        addresses = sorted(insns)
        next_address = dict(zip(addresses, addresses[1:]))
    visited, pending = set(), [entry]
    while pending:
        address = pending.pop()
        if address in visited:
            continue
        if address not in insns:
            raise ValueError(f'missing instruction {address:#x}')
        visited.add(address)
        mnemonic, operand = insns[address]
        if mnemonic.startswith('ret') or mnemonic in ('int3', 'ud2'):
            continue
        if mnemonic.startswith('j'):
            if not re.fullmatch(r'0x[0-9a-f]+', operand):
                raise ValueError(f'indirect branch at {address:#x}')
            target = int(operand, 16)
            if abs(target - entry) > 0x2000:
                raise ValueError(f'unclassified tail branch at {address:#x}')
            pending.append(target)
            if mnemonic.startswith('jmp'):
                continue
        if address not in next_address:
            raise ValueError(f'missing continuation at {address:#x}')
        pending.append(next_address[address])
        if len(visited) > 3000:
            raise ValueError('instruction bound exceeded')
    return [[address, *insns[address]] for address in sorted(visited)]


def validate(row, pe, image_sha256, insns, root=ROOT, next_address=None):
    """Reject changed images, entry identities, instructions or source dependencies."""
    if row['image'] != 'BF2.exe' or row['image_sha256'] != image_sha256:
        raise ValueError('different original image')
    executor, table = int(row['executor'], 16), int(row['vtable'], 16)
    if pe.section(table) != '.rdata' or pe.dword(table + 0x5c) != executor:
        raise ValueError('different executor vtable entry')
    if digest(body(insns, executor, next_address)) != row['instruction_sha256']:
        raise ValueError('executor instructions changed')
    dependencies = json.loads(row['source_files'])
    if row['file'] not in dependencies:
        raise ValueError('missing invocation dependency')
    for name, expected in dependencies.items():
        path = root / name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError('source dependency changed: ' + name)
    if row['outcome'] not in ('equal', 'differs', 'not established'):
        raise ValueError('unknown comparison outcome')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, help='original Windows 1.50 program directory')
    parser.add_argument('--listing', type=Path, required=True)
    parser.add_argument('--evidence', type=Path,
                        default=ROOT / 'docs/tracks/client/console-handler-evidence.csv')
    parser.add_argument('--check', action='store_true', required=True)
    args = parser.parse_args()
    require_input(parser, args, '--game', 'BF2_RETAIL_GAME_DIR')
    binary = args.game / 'BF2.exe'
    pe = PE(binary)
    image_sha256 = hashlib.sha256(binary.read_bytes()).hexdigest()
    # A stale listing cannot validate a different file with unchanged source hashes.
    marker = args.listing.with_suffix(args.listing.suffix + '.sha256')
    if not args.listing.exists() or not marker.exists() or marker.read_text().strip() != image_sha256:
        args.listing.parent.mkdir(parents=True, exist_ok=True)
        with args.listing.open('w') as stream:
            subprocess.run(['objdump', '-d', '--no-show-raw-insn', str(binary)],
                           stdout=stream, check=True)
        marker.write_text(image_sha256 + '\n')
    rows = list(csv.DictReader(args.evidence.open()))
    insns = instructions(args.listing, {int(row['executor'], 16) for row in rows})
    addresses = sorted(insns)
    next_address = dict(zip(addresses, addresses[1:]))
    failures = []
    for row in rows:
        try:
            validate(row, pe, image_sha256, insns, next_address=next_address)
        except (ValueError, KeyError) as error:
            failures.append(row['console_name'] + ': ' + str(error))
    if failures:
        print('\n'.join(failures), file=sys.stderr)
        return 1
    print(f'{len(rows)} client console inspections: image, vtables, instructions and source dependencies agree')
    return 0


if __name__ == '__main__':
    sys.exit(main())
