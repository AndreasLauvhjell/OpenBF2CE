#!/usr/bin/env python3
"""[CHOSEN, not recovered] Inspect frozen data obligations in both original PEs.

This report supplies binary evidence, never admissions. The operand verifier
separately checks every slot/relocation dependency before releasing a function.
"""
import argparse
import collections
import csv
import hashlib
import io
import json
from pathlib import Path
import subprocess
from types import SimpleNamespace

import client_classify
from input_paths import input_path
from pe_data import Evidence
from pe_flow import LINE, import_slot, relative
from pe_ledger import Image
from server_twins import Instructions
from twin_operands import Operands

ROOT = Path(__file__).resolve().parents[2]


def selected_instructions(path, pe):
    """Stream fresh objdump twice; retain throw windows and complete getters."""
    def listing():
        with subprocess.Popen(['objdump', '-d', '-M', 'intel', str(path)],
                              stdout=subprocess.PIPE, text=True) as process:
            for line in process.stdout:
                if match := LINE.match(line):
                    yield int(match[1], 16), bytes.fromhex(match[2]), ' '.join(match[3].split())
            if process.wait():
                raise ValueError('objdump failed: ' + str(path))
    slots = {a for a, name in pe.imports.items() if name.endswith('!_CxxThrowException')}
    thunks = {pc for pc, raw, _ in listing() if raw[:2] == b'\xff\x25' and import_slot(raw) in slots}
    selected, previous = Instructions(), collections.deque(maxlen=7)
    for pc, raw, text in listing():
        previous.append((pc, raw, text))
        if ((raw[:1] == b'\xe8' and relative(raw, pc) in thunks) or import_slot(raw) in slots or
                (raw == b'\xc3' and len(previous) > 1 and previous[-2][1][:1] == b'\xb8')):
            for address, code, spelling in previous:
                selected[address], selected.texts[address] = code, spelling
    return selected


def csv_text(rows, fields):
    stream = io.StringIO()
    writer = csv.DictWriter(stream, fields, lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def detail(evidence, address):
    if record := evidence.descriptors.get(address):
        return ('exception-type-descriptor', record['name'],
            f"throw call {record['call']:#010x}; ThrowInfo {record['throw_info']:#010x}; "
            f"array {record['array']:#010x}; CatchableType {record['catchable']:#010x}; "
            f"name at {address+8:#010x}; complete format length {record['size']}; vptr {record['vptr']:#010x}")
    if record := evidence.constants.get(address):
        return ('zlib-crc-table', f"crc_table[{record['index']}][256]",
            f"complete upstream 2048-word initializer at {record['base']:#010x}; "
            f"getter {record['getter']:#010x}; subarray length {record['size']}")
    if record := evidence.tables.get(address):
        return ('rtti-vtable', record['name'], json.dumps(record, sort_keys=True, separators=(',', ':')))
    try:
        raw = evidence.read(address, 32)
    except ValueError:
        raw = b''
    if evidence.pe.section(address) == '.rdata':
        return ('unbounded-readonly-object', 'read-only constant or vtable; full identity/bound unproved', raw.hex())
    return ('unanchored-writable-object', 'writable static storage; exact ownership/bound unproved', raw.hex())


def generate(root, game):
    images, evidence, ranges = [], [], []
    for name, sub in (('BF2.exe', 'BF2exe'), ('Bf2_w32ded.exe', 'Bf2_w32ded')):
        path = game / name
        client_classify.verify_image(path, root / 'out/name-map/exports' / sub, name)
        pe = Image(path)
        pe.relocations.sort()
        images.append(pe)
        ranges.append(client_classify.body_ranges(root / 'out/name-map/exports' / sub / 'effects-ranges.tsv'))
    ops = SimpleNamespace(images=images, ranges=ranges)
    ops.read = lambda side, address, size: Operands.read(ops, side, address, size)
    source = (root / 'Code/BF2/External/zlib-1.2.3/crc32.h').read_text()
    for side, (name, pe) in enumerate(zip(('BF2.exe', 'Bf2_w32ded.exe'), images)):
        ins = selected_instructions(game / name, pe)
        record = Evidence(ops, side)
        record.rtti_tables()
        record.exception_descriptors(ins)
        record.zlib_tables(source, ins)
        evidence.append(record)
    with (root / 'tools/tracks/fixtures/twin-data-scope.csv').open() as stream:
        scope = list(csv.DictReader(stream))
    with (root / 'tools/tracks/fixtures/twin-data-observations.csv').open() as stream:
        observations = {(r['address'], r['server']): r for r in csv.DictReader(stream)}
    focus, tables = [], []
    for row in scope:
        pair = [int(row[key], 16) for key in ('address', 'server')]
        descriptions = [detail(e, a) for e, a in zip(evidence, pair)]
        if int(row['priority']) <= 50:
            proven = (descriptions[0][:2] == descriptions[1][:2] and
                      descriptions[0][0] in ('exception-type-descriptor', 'zlib-crc-table', 'rtti-vtable'))
            observation = observations.get((row['address'], row['server'])) if not proven else None
            if not proven and observation is None:
                raise ValueError('priority root has no individual inspection: ' + row['address'])
            focus.append(dict(row, object=observation['object'] if observation else descriptions[0][1],
                evidence_kind=descriptions[0][0],
                client_evidence=observation['client_evidence'] if observation else descriptions[0][2],
                dedicated_evidence=observation['dedicated_evidence'] if observation else descriptions[1][2],
                state='identity and format bound established; dependency proofs required' if proven else
                      'pending: ' + observation['missing_proof']))
        if row['cause'] == 'vtable-bound':
            locators = []
            for e, a in zip(evidence, pair):
                try:
                    locators.append(json.dumps(e.locator(a), sort_keys=True, separators=(',', ':')))
                except ValueError as error:
                    locators.append(f'{a-4:#010x}: {error}')
            tables.append(dict(address=row['address'], server=row['server'],
                client_locator=locators[0], dedicated_locator=locators[1],
                state='pending: no complete paired RTTI identity/bound' if
                      any(a not in e.tables for e, a in zip(evidence, pair)) else 'paired RTTI available'))
    inventory = []
    for side, e in enumerate(evidence):
        for kind, records in (('exception-type-descriptor', e.descriptors), ('rtti-vtable', e.tables),
                              ('zlib-crc-table', e.constants)):
            for address, record in sorted(records.items()):
                inventory.append(dict(image=('BF2.exe', 'Bf2_w32ded.exe')[side],
                    address=f'0x{address:08X}', evidence_kind=kind,
                    evidence=json.dumps(record, sort_keys=True, separators=(',', ':'))))
    outputs = {
        'twin-data-evidence.csv': csv_text(focus, (*scope[0], 'object', 'evidence_kind', 'client_evidence', 'dedicated_evidence', 'state')),
        'twin-rtti-evidence.csv': csv_text(tables, ('address', 'server', 'client_locator', 'dedicated_locator', 'state')),
        'twin-data-records.csv': csv_text(inventory, ('image', 'address', 'evidence_kind', 'evidence')),
    }
    inputs = dict(image_sha256=[hashlib.sha256(pe.data).hexdigest() for pe in images],
                  crc_source_sha256=hashlib.sha256(source.encode()).hexdigest())
    outputs['twin-data-inputs.json'] = json.dumps(inputs, indent=2) + '\n'
    baseline_path = root / 'tools/tracks/fixtures/twin-data-baseline.csv'
    if baseline_path.exists():
        with baseline_path.open() as stream:
            baseline = {r['address']: r for r in csv.DictReader(stream)}
        with (root / 'docs/tracks/client/twin-operand-recheck.csv').open() as stream:
            audit = {(r['address'], r['server'], r['route']): r for r in csv.DictReader(stream)}
        with (root / 'docs/tracks/client/twin-routes.csv').open() as stream:
            routes = list(csv.DictReader(stream))
        if set(baseline) != {r['address'] for r in routes}:
            raise ValueError('data comparison population changed')
        holdout_path = root / 'docs/tracks/client/twin-data-holdout.csv'
        prior = {}
        if holdout_path.exists():
            with holdout_path.open() as stream:
                prior = {r['address']: r['judgment'] for r in csv.DictReader(stream)}
        holdout = []
        for row in routes:
            before = baseline[row['address']]
            if not row['route'] or before['passed'] == '1':
                continue
            pairs = collections.defaultdict(set)
            decision = audit[row['address'], row['server'], row['basis']]
            for kind, _, a, b, _ in json.loads(decision['dependencies']):
                if kind in ('exception-type-descriptor', 'zlib-crc-table', 'rtti-vtable'):
                    pairs[kind].add((f'0x{a:08X}', f'0x{b:08X}'))
            if not pairs:
                # Context and candidate corrections have their own hold-out.
                # This table contains only rows with data-family certificates.
                continue
            holdout.append(dict(address=row['address'], server=row['server'],
                evidence_kind=';'.join(sorted(pairs)),
                data_pairs=json.dumps({k: sorted(v) for k, v in sorted(pairs.items())}, separators=(',', ':')),
                prior_body=before['body'], judgment=prior.get(row['address'], 'pending')))
        outputs['twin-data-holdout.csv'] = csv_text(holdout,
            ('address', 'server', 'evidence_kind', 'data_pairs', 'prior_body', 'judgment'))
    return outputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    valid = True
    for name, text in generate(args.root, input_path(None, 'BF2_RETAIL_GAME_DIR')).items():
        path = args.root / 'docs/tracks/client' / name
        if args.check:
            if not path.exists() or path.read_text() != text:
                print('stale: ' + str(path))
                valid = False
        else:
            path.write_text(text)
    return 0 if valid else 1


if __name__ == '__main__':
    raise SystemExit(main())
