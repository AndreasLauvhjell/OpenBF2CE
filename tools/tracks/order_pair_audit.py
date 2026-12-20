#!/usr/bin/env python3
"""[CHOSEN, not recovered] Audit imported order candidates without admitting rows.

Compare each recorded dedicated body and its immediate address neighbours. A
masked body match establishes only a shape; operands and function identity remain
separate obligations. Missing translation-unit boundaries are reported explicitly.
"""
import argparse
from bisect import bisect_left
import collections
import csv
import hashlib
import json
from pathlib import Path

import client_classify
import client_pairings
import compiler_variants
from input_paths import input_path
from pe_ledger import Image
import pe_flow
import server_twins
from twin_roots import csv_text

ROOT = Path(__file__).resolve().parents[2]


def disposition(recorded, matches, failures=()):
    matches = set(matches)
    if failures:
        return 'not established: incomplete comparison'
    if len(matches) > 1:
        return 'ambiguous'
    if matches == {recorded}:
        return 'confirmed (unique body shape)'
    if matches:
        return 'alternative neighbour: identity evidence required'
    return 'not established: no equal body'


def generate(root, game):
    client_pairings.validate(game)
    with (root / 'out/progress-inputs/client-ledger.tsv').open(newline='') as stream:
        source = list(csv.DictReader(stream, delimiter='\t'))
    with (root / 'docs/tracks/client/client-pairing-provenance.csv').open(newline='') as stream:
        live = {r['address']: r for r in csv.DictReader(stream)}
    directory = root / 'docs/tracks/client'
    with (directory / 'twin-routes.csv').open(newline='') as stream:
        proved_callers = {r['address'] for r in csv.DictReader(stream) if r['route']}
    choices = collections.defaultdict(list)
    with (directory / 'callee-correspondence.csv').open(newline='') as stream:
        for site in csv.DictReader(stream):
            if site['address'] in proved_callers and site['evidence'] != 'unproven':
                choices[site['client_target'], site['dedicated_target']].append(
                    {k: site[k] for k in ('address', 'server', 'client_site', 'dedicated_site', 'evidence', 'detail')})
    paths = [game / name for name in ('BF2.exe', 'bf2_w32ded.exe')]
    images, ranges, instructions, flows = [], [], [], []
    for path, sub in zip(paths, ('BF2exe', 'Bf2_w32ded')):
        export = root / 'out/name-map/exports' / sub
        client_classify.verify_image(path, export, path.name)
        pe = Image(path)
        pe.relocations.sort()
        rs = client_classify.body_ranges(export / 'effects-ranges.tsv')
        ins = server_twins.disassembly(path)
        images.append(pe)
        ranges.append(rs)
        instructions.append(ins)
        flows.append(pe_flow.Flow(path, pe, rs, ins))
    entries = sorted(ranges[1])
    protection = compiler_variants.protection(images[1])
    records = []
    for row in source:
        if row['match'] != 'order:medium':
            continue
        a, b = (int(row[k], 16) for k in ('pe', 'ded'))
        index = bisect_left(entries, b)
        peers = sorted(set(entries[max(0, index-1):index+2]) | {b})
        comparisons, matches, failures = [], [], []
        for peer in peers:
            reason, route = '', ''
            try:
                bodies = [f.body(entry, 32768) for f, entry in zip(flows, (a, peer))]
                reason = server_twins.compare(dict(address=hex(a), server=hex(peer), size=str(bodies[0].size)),
                    *images, {a: bodies[0].ranges}, {peer: bodies[1].ranges},
                    *({pc: v[0] for pc, v in body.instructions.items()} for body in bodies))
                if not reason:
                    route = 'complete flow modulo relocated operands'
                else:
                    reason, _ = compiler_variants.compare(*images, *bodies, {}, protection,
                        tuple(f.return_cleanup for f in flows), target_check=lambda x, y: None)
                    if not reason:
                        route = 'complete flow with checked frame normalization; operands pending'
                if not reason:
                    matches.append(peer)
            except ValueError as error:
                # Exported noncontiguous EH bodies are useful shape evidence
                # even when the ordinary flow reader cannot establish ownership.
                reason = str(error)
                if a in ranges[0] and peer in ranges[1]:
                    exported = server_twins.compare(dict(address=hex(a), server=hex(peer),
                        size=str(sum(n for _, n in ranges[0][a]))), *images, *ranges, *instructions)
                    if not exported:
                        matches.append(peer)
                        route = 'exported ranges modulo operands; flow ownership pending'
                    else:
                        failures.append(peer)
                else:
                    failures.append(peer)
            comparisons.append(dict(server=f'0x{peer:08X}', match=bool(route), route=route, refusal=reason))
        operand_matches = [int(r['server'], 16) for r in comparisons if r['match'] and 'normalization' not in r['route']]
        state = disposition(b, operand_matches, failures)
        normalized_state = disposition(b, matches, failures)
        if row['pe'] == '0x00446B10':
            state = 'wrong: corrected by complete dispatch and aligned caller instructions'
            normalized_state = state
        current = live[row['pe']]
        caller_choices = choices.get((row['pe'], current['server']), [])
        records.append(dict(address=row['pe'], asserted_server=row['ded'], server=current['server'],
            state=state, matches=';'.join(f'0x{x:08X}' for x in operand_matches),
            frame_normalized_state=normalized_state,
            frame_normalized_matches=';'.join(f'0x{x:08X}' for x in matches),
            comparisons=json.dumps(comparisons, sort_keys=True, separators=(',', ':')),
            translation_unit_scope='not established: imported run is not a TU boundary',
            choice_evidence='client_pairings.validate: complete +10 wrappers and aligned caller; old target dispatches +8C'
                if row['pe'] == '0x00446B10' else
                'completed caller positions select the recorded counterpart at the listed sites' if caller_choices else
                'pending: operand/caller identity not established by shape',
            completed_caller_choices=json.dumps(caller_choices, sort_keys=True, separators=(',', ':')),
            resting_body=current['body'], resting_body_evidence=current['body_evidence'],
            resting_twin_basis=current['twin_basis'], resting_twin_refusal=current['twin_refusal']))
    counts = collections.Counter(r['state'] for r in records)
    summary = dict(candidates=len(records), counts=dict(sorted(counts.items())),
        frame_normalized_counts=dict(sorted(collections.Counter(r['frame_normalized_state'] for r in records).items())),
        image_sha256={path.name: hashlib.sha256(pe.data).hexdigest() for path, pe in zip(paths, images)},
        input_sha256=hashlib.sha256((root / 'out/progress-inputs/client-ledger.tsv').read_bytes()).hexdigest(),
        scope='immediate address neighbours, including boundary neighbours; TU runs not available',
        admissions_changed=False)
    return {'order-pair-audit.csv': csv_text(records, tuple(records[0])),
            'order-pair-audit.json': json.dumps(summary, indent=2) + '\n'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    outputs = generate(ROOT, input_path(None, 'BF2_RETAIL_GAME_DIR'))
    valid = True
    for name, content in outputs.items():
        path = ROOT / 'docs/tracks/client' / name
        if args.check:
            if not path.exists() or path.read_text() != content:
                print('stale: ' + name)
                valid = False
        else:
            path.write_text(content)
    return 0 if valid else 1


if __name__ == '__main__':
    raise SystemExit(main())
